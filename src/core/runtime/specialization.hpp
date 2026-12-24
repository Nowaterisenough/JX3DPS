#pragma once

#include <span>

#include "descriptors.hpp"

namespace JX3DPS::runtime {

struct NameBinding
{
    std::string_view name;
    Slot             slot;
};

struct SkillCatalog
{
    std::span<const SkillDescriptor>  skills;
    std::span<const BuffDescriptor>   buffs;
    std::span<const Slot>             castable;
    std::span<const std::string_view> skillAliases, buffAliases;
    std::span<const NameBinding>      extraBuffNames{};
    std::array<CompileOptions::ResourceName, 3> resources{};
    std::span<const NameBinding>      items{};

    Slot ItemSlot(std::string_view name) const
    {
        for (const auto &item : items)
            if (item.name == name) return item.slot;
        return INVALID_SLOT;
    }

    std::string_view ItemName(Slot slot) const
    {
        for (const auto &item : items)
            if (item.slot == slot) return item.name;
        return {};
    }

    std::string_view ActionName(Slot slot) const
    {
        const auto item = ItemName(slot);
        return item.empty() ? skills[slot].name : item;
    }
};

inline CompileOptions CatalogMacroOptions(SkillCatalog catalog, bool debug = true)
{
    CompileOptions options;
    options.skill_count     = catalog.skills.size();
    options.buff_count      = catalog.buffs.size();
    options.keep_debug_info = debug;
    options.resources       = catalog.resources;
    options.resolve_item    = [catalog](std::string_view name) { return catalog.ItemSlot(name); };
    options.resolve_skill   = [catalog](std::string_view name) {
        for (const auto slot : catalog.castable) {
            if (name == catalog.skills[slot].name || name == catalog.skillAliases[slot]) {
                return slot;
            }
        }
        // Cooldown and last-action conditions also accept the displayed item name.
        return catalog.ItemSlot(name);
    };
    options.legacy_target_alias = [catalog](Slot slot) { return catalog.buffs[slot].legacy_target_alias; };
    options.resolve_buff = [catalog](std::string_view name) {
        for (std::size_t slot = 0; slot < catalog.buffs.size() && slot < INVALID_SLOT; ++slot) {
            if (name == catalog.buffs[slot].name || name == catalog.buffAliases[slot]) {
                return static_cast<Slot>(slot);
            }
        }
        for (const auto &binding : catalog.extraBuffNames) {
            if (name == binding.name) {
                return binding.slot;
            }
        }
        return INVALID_SLOT;
    };
    return options;
}

// Each configuration names its module. Selection happens before entering the
// common simulator; the hot loop does not dispatch on a specialization ID.
template <class Config>
auto PrepareConfiguration(const Config &config)
{
    return Config::RuntimeModule::Prepare(config);
}

template <class Config>
auto LoadSpecialization(const Config &config)
{
    using Rules = typename Config::RuntimeModule::Rules;
    return Rules(PrepareConfiguration(config));
}

} // namespace JX3DPS::runtime
