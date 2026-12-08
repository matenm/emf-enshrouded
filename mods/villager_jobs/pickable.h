#pragma once
// villager_jobs: what the gather job may pick up in the world, kept apart from villager_jobs.cpp so tests run it over a
// fake API.
#include <cstdint>

#include "emf/emf.hpp"
#include "emf/generated/components.hpp"

namespace jobs {

// A component on the entity or on its template.
template <class T>
bool has(emf::World w, uint32_t id) {
    return w.get<T>(id) || w.get_template<T>(id);
}

// A loose pickup (twigs, stones, a dropped stack). Since game build 8d78244d73c3 (seen in game) it carries a
// DynamicRuntimePickupItem of its own and a RuntimePickupItem on its template, and no PickupItem.
inline bool is_loose_pickup(emf::World w, uint32_t id) {
    namespace gen = emf::gen::ecs;
    return w.get<gen::DynamicRuntimePickupItem>(id) || has<gen::RuntimePickupItem>(w, id);
}

// A wild pickable (the gather job): loot that the game removes when taken, not a loose pickup, crop root, collectible
// (skeletons, fossils, meteorites), container or death bag (InventorySetup: their items sit in linked inventories),
// and not already looted (it fades out for a while). Crop stages look the same: scan_world leaves them out.
inline bool is_pickable(emf::World w, uint32_t id) {
    namespace gen = emf::gen::ecs;
    if (!w.get<gen::InteractionOfferRuntime>(id) || !has<gen::DestroyOnLoot>(w, id) || !has<gen::DefaultInventory>(w, id) ||
        w.get<gen::DynamicGrowth>(id) || is_loose_pickup(w, id) || has<gen::AreaLootOverride>(w, id) ||
        has<gen::InventorySetup>(w, id) || w.get<gen::Inventory>(id) || w.get<gen::DestroyOnLootActivated>(id))
        return false;
    const auto* d = w.get<gen::DestroyOnLoot>(id);
    return !(d && d->shouldDestroy);
}

}  // namespace jobs
