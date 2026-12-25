// SPDX-License-Identifier: BSD-2-Clause

// This code is part of the sfizz library and is licensed under a BSD 2-clause
// license. You should have receive a LICENSE.md file along with the code.
// If not, contact the sfizz maintainers at https://github.com/sfztools/sfizz

#include "Activations.h"
#include "Layer.h"
#include "Region.h"
#include <absl/algorithm/container.h>

namespace sfz {

LayerEvents::LayerEvents(const Region& region) noexcept
    : upKeyswitch(region.upKeyswitch)
    , downKeyswitch(region.downKeyswitch)
    , previousKeyswitch(region.previousKeyswitch)
{
    const auto setRange = [](BitArray<128>& keys, const UncheckedRange<uint8_t>& range) {
        for (unsigned key = range.getStart(); key <= range.getEnd() && key < keys.bit_size(); ++key)
            keys.set(key);
    };

    setRange(notes, region.keyRange);

    // The range replaces the single keyswitch
    if (region.lastKeyswitchRange)
        setRange(lastKeyswitches, *region.lastKeyswitchRange);
    else if (region.lastKeyswitch)
        lastKeyswitches.set(*region.lastKeyswitch);

    for (const auto& trigger : region.ccTriggers)
        ccs.set(trigger.cc);

    for (const auto& condition : region.ccConditions)
        ccs.set(condition.cc);

    if (region.trigger == Trigger::release) {
        ccs.set(region.sustainCC);
        ccs.set(region.sostenutoCC);
    }
}

namespace {

    using LayerViewVector = Activations::LayerViewVector;

    void insertLayer(LayerViewVector& list, Layer& layer)
    {
        const auto comesBefore = [](int index, const Layer* other) { return index < other->getIndex(); };
        list.insert(absl::c_upper_bound(list, layer.getIndex(), comesBefore), &layer);
    }

    void eraseLayer(LayerViewVector& list, const Layer& layer) noexcept
    {
        const auto it = absl::c_find(list, &layer);
        if (it != list.end())
            list.erase(it);
    }

    template <size_t N>
    void changeLists(std::array<LayerViewVector, N>& lists, Layer& layer,
        const BitArray<N>& before, const BitArray<N>& after)
    {
        for (size_t i = 0; i < N; ++i) {
            if (before.test(i) == after.test(i))
                continue;

            if (after.test(i))
                insertLayer(lists[i], layer);
            else
                eraseLayer(lists[i], layer);
        }
    }

    void changeLists(std::array<LayerViewVector, 128>& lists, Layer& layer,
        absl::optional<uint8_t> before, absl::optional<uint8_t> after)
    {
        if (before == after)
            return;

        if (before)
            eraseLayer(lists[*before], layer);

        if (after)
            insertLayer(lists[*after], layer);
    }

} // namespace

void Activations::changeEvents(Layer& layer, const LayerEvents& events)
{
    const LayerEvents& before = layer.events_;
    changeLists(note, layer, before.notes, events.notes);
    changeLists(lastKeyswitch, layer, before.lastKeyswitches, events.lastKeyswitches);
    changeLists(upKeyswitch, layer, before.upKeyswitch, events.upKeyswitch);
    changeLists(downKeyswitch, layer, before.downKeyswitch, events.downKeyswitch);
    changeLists(cc, layer, before.ccs, events.ccs);

    if (before.previousKeyswitch && !events.previousKeyswitch)
        eraseLayer(previousKeyswitch, layer);
    else if (!before.previousKeyswitch && events.previousKeyswitch)
        insertLayer(previousKeyswitch, layer);

    layer.events_ = events;
}

void Activations::update(Layer& layer)
{
    changeEvents(layer, LayerEvents { layer.getRegion() });
}

void Activations::remove(Layer& layer) noexcept
{
    changeEvents(layer, {});
}

void Activations::reserveFor(const Region& region, size_t size)
{
    const LayerEvents events { region };
    const auto reserveAll = [size](auto& lists, const auto& numbers) {
        for (size_t i = 0; i < lists.size(); ++i) {
            if (numbers.test(i))
                lists[i].reserve(size);
        }
    };

    reserveAll(note, events.notes);
    reserveAll(lastKeyswitch, events.lastKeyswitches);
    reserveAll(cc, events.ccs);
    if (events.upKeyswitch)
        upKeyswitch[*events.upKeyswitch].reserve(size);

    if (events.downKeyswitch)
        downKeyswitch[*events.downKeyswitch].reserve(size);

    if (events.previousKeyswitch)
        previousKeyswitch.reserve(size);
}

void Activations::takeRoom(Activations& other) noexcept
{
    const auto take = [](LayerViewVector& list, LayerViewVector& larger) {
        if (larger.capacity() <= list.capacity())
            return;

        larger.assign(list.begin(), list.end());
        list.swap(larger);
    };
    const auto takeAll = [&take](auto& lists, auto& larger) {
        for (size_t i = 0; i < lists.size(); ++i)
            take(lists[i], larger[i]);
    };

    takeAll(lastKeyswitch, other.lastKeyswitch);
    takeAll(downKeyswitch, other.downKeyswitch);
    takeAll(upKeyswitch, other.upKeyswitch);
    take(previousKeyswitch, other.previousKeyswitch);
    takeAll(note, other.note);
    takeAll(cc, other.cc);
}

} // namespace sfz
