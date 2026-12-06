// Consumable item ids of the Xbox Series 1.0.2.1 build, for the opt-in
// third-person fallback while an item is used or held.
//
// GET_ITEM_INTERACTION_ITEM_ID returns the low 32 bits of the item name's
// hash, which is the joaat32 of the name (e.g. consumable_drink_soda_can_002
// is 0x3F9C09B6, the value measured in game). Names are from the community
// hash database for this build; the table is sorted by hash.
#pragma once

#include <cstdint>

namespace fp {

struct ConsumableItem {
    std::uint32_t hash;
    const char* name;
};

inline constexpr ConsumableItem kConsumableItems[] = {
    {0x016F1802u, "consumable_food_candy_bar_001"},
    {0x06210773u, "consumable_pocket_manifestick_001"},
    {0x084E4017u, "consumable_food_ready_meal_001"},
    {0x08C43C79u, "consumable_drink_coffee_low_001"},
    {0x0C6E5DB4u, "consumable_drink_beer_pack_002"},
    {0x11B52F05u, "consumable_pocket_bullshark_001"},
    {0x140FB29Au, "consumable_drink_soda_can_003"},
    {0x1B00D542u, "consumable_drink_beer_bottle_logger_001"},
    {0x1B91FBFBu, "consumable_drink_beer_pack_005"},
    {0x1BFBEE46u, "consumable_food_chips_phatchips_001"},
    {0x24E8FFC5u, "consumable_drink_smoothie_002"},
    {0x258B0101u, "consumable_drink_smoothie_001"},
    {0x2A91A3B2u, "consumable_drink_whiskey_bottle_001"},
    {0x2BEDA44Au, "consumable_food_energy_bar_001"},
    {0x2C9435B6u, "consumable_pocket_cigars_001"},
    {0x2D06662Eu, "consumable_pocket_pills_001"},
    {0x2E232A99u, "consumable_drink_wine_bottle_red_low_001"},
    {0x306775F6u, "consumable_food_candy_bar_002"},
    {0x342C6FB4u, "consumable_food_hotdog_001"},
    {0x367DE062u, "consumable_drink_beer_bottle_patriot_001"},
    {0x36E74621u, "consumable_food_cereal_box_003"},
    {0x38586BE1u, "consumable_pocket_manifestick_002"},
    {0x3C9C3511u, "consumable_pocket_cigarettes_001"},
    {0x3F9C09B6u, "consumable_drink_soda_can_002"},
    {0x40E3C482u, "consumable_drink_soda_can_cbd_001"},
    {0x422829A1u, "consumable_drink_coffee_mid_001"},
    {0x4C3A3065u, "consumable_drink_wine_glass_white_high_001"},
    {0x507F402Du, "consumable_drink_champagne_bottle_low_001"},
    {0x5377EBC6u, "consumable_drink_beer_pack_006"},
    {0x559C7B9Fu, "consumable_drink_bottle_protein_shake_001"},
    {0x590FF684u, "consumable_food_chips_bocadillos_001"},
    {0x5CFD3336u, "consumable_food_mac_and_cheese_001"},
    {0x644970A6u, "consumable_drink_beer_bottle_pindayho_001"},
    {0x65F8D66Fu, "consumable_drink_soda_can_004"},
    {0x69BC5388u, "consumable_drink_water_bottle_001"},
    {0x6CE9804Cu, "consumable_drink_beer_can_pisswasser_001"},
    {0x71368DCFu, "consumable_pocket_health_bar_001"},
    {0x74D97430u, "consumable_drink_soda_can_001"},
    {0x835296DDu, "consumable_food_empanada_001"},
    {0x8C89F165u, "consumable_food_cereal_box_001"},
    {0x9323DAC4u, "consumable_food_appetizer_001"},
    {0x980A7E5Eu, "consumable_drink_coffee_high_001"},
    {0x9A004546u, "consumable_drink_beer_bottle_barracho_001"},
    {0x9ACF60DCu, "consumable_food_candy_001"},
    {0xA1DE5A95u, "consumable_pocket_weed_420"},
    {0xA3E67035u, "consumable_drink_beer_bottle_dreich_001"},
    {0xA73AAF14u, "consumable_food_condiment_001"},
    {0xA8B4C17Au, "consumable_drink_beer_bottle_lavazas_001"},
    {0xA97B9828u, "consumable_drink_beer_pack_001"},
    {0xAA685F49u, "consumable_drink_soda_can_005"},
    {0xAEF4A2D2u, "consumable_drink_beer_pack_003"},
    {0xB04826ADu, "consumable_drink_wine_glass_rose_high_001"},
    {0xB1162090u, "consumable_drink_coffee_cappuccino_001"},
    {0xB34B51F9u, "consumable_food_sandwich_001"},
    {0xB6332257u, "consumable_drink_smoothie_003"},
    {0xB8399391u, "consumable_food_donut_001"},
    {0xBD76596Eu, "consumable_drink_beer_bottle_stronzo_001"},
    {0xC16EC68Au, "consumable_drink_soda_bottle_001"},
    {0xC2AF49A0u, "consumable_food_chips_flamingos_001"},
    {0xC6D70677u, "consumable_drink_wine_glass_red_high_001"},
    {0xCFA0513Au, "consumable_food_noodles_001"},
    {0xD36B5C2Bu, "consumable_drink_coffee_grounds_001"},
    {0xDBECA8C0u, "consumable_pocket_vape_001"},
    {0xDD0AC33Au, "consumable_drink_champagne_glass_001"},
    {0xE4679774u, "consumable_food_chips_quads_001"},
    {0xE7DB948Fu, "consumable_drink_beer_pack_004"},
    {0xEB2F2D22u, "consumable_drink_coffee_mug_001"},
    {0xEF98FD0Eu, "consumable_food_cake_001"},
    {0xF1141769u, "consumable_drink_energy_drink_001"},
    {0xF3B3957Bu, "consumable_food_chips_maizeballs_001"},
    {0xF4FB87A5u, "consumable_food_raw_meat"},
    {0xF6267653u, "consumable_drink_beer_bottle_pisswasser_001"},
    {0xF6F998E4u, "consumable_drink_coffee_low_002"},
    {0xF7680B7Au, "consumable_food_fruit_apple_001"},
    {0xFB46C2FDu, "consumable_food_energy_bar_002"},
};

inline const ConsumableItem* FindConsumable(std::uint32_t hash) {
    for (const ConsumableItem& item : kConsumableItems) {
        if (item.hash == hash) return &item;
    }
    return nullptr;
}

}  // namespace fp
