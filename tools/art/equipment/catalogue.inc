// [U-777] Group related objects by their construction. Unlisted equipment must get an explicit art assignment.
void Art::draw() {
    using Painter = void (Art::*)();
    struct Group {
        Painter paint;
        S names;
    };
    static constexpr Group groups[] = {
        {&Art::edge_weapon, "ancient_relic_blade bender_breaker bloodpact_blade bloodthirst_blade bone_dagger bone_whittler "
                            "broad_saber brushcutter_machete colossus_cleaver crystal_edge dao_sword draining_blade dueling_saber "
                            "dusk_edge duskwing_dagger edge_of_opportunity edge_of_ruin ether_blade executioner_greatblade "
                            "frostchain_edge frostrunner_blade giantsbane gluttony_blade guardian_blade hawk_blade hex_blade "
                            "hubris_of_the_fallen hungering_blade jagged_shiv keen_edge labyrinth_blade mana_leech_blade mercury_sabre "
                            "moon_edge_kris needle_point nightfall_blade notched_dagger novices_blade pathseer_knife phantom_blade "
                            "phantom_sabre pointed_stiletto raiders_edge rift_cleaver ruin_blade ruinous_blade scatter_blade "
                            "scavengers_knife shade_blade shadow_knife silver_ghost_blade sky_cutter sleet_edge soulreaver spellbane "
                            "spellcut_blade spirit_edge spirit_world_rapier spiritcallers_blade squires_blade storm_edge "
                            "sundering_blade swallow_blade swift_dagger thiefs_edge trailburst_blade triune_blade twilight_edge "
                            "twin_echo_sword twin_fang_blade venom_edge voltaic_shiv waltz_of_blades warlords_edge whirlstorm_dagger "
                            "whispering_blade wildfury_blade wind_wisp_blade woundbringer wraithknife "},
        {&Art::pole, "abyss_cudgel bloodpact_sickle cleaving_maul comet_hammer crescent_axe critter_sickle depth_hook "
                     "dragon_bone_halberd dragon_spear dragonrage_spear fire_lance_i fire_lance_ii fire_lance_iii fire_lance_iv "
                     "fire_lance_v gallows_axe guardian_hammer hearth_axe heavy_cudgel hewing_pick hullsplitter hunting_spear "
                     "ice_pick long_spear mantle_breaker meteor_iron_hammer needlepoint_lance quarrel_maul reapers_handle "
                     "reapers_scythe ruinous_maul sandstorm_pike siege_maul skull_mace sky_halberd skybreaker stone_cudgel "
                     "storm_axe storm_hammer storm_pike stormbreaker_glaive sunfire_scythe thunder_hammer titans_mallet "
                     "twin_hooks unweaving_spike warhammer_of_pace whaling_harpoon whirling_reaver woodcutters_hatchet "},
        {&Art::staff, "arcane_spire binding_rod bo_staff brook_staff charm_stick charm_wand cinder_wand corroding_wand eon_rod "
                      "frostfang_scepter gale_scepter glacier_scepter grand_spirit_rod gurus_staff hermits_staff hollow_staff "
                      "hollow_wand lion_turtle_scepter malign_scepter mystic_bamboo_staff oracles_rod sage_scepter "
                      "shepherds_crook spirit_staff spirit_wand spring_sceptre squall_rod staff_of_the_moon_spirit "
                      "starfall_scepter tidecallers_reach tornado_scepter tricksters_rod wind_staff witherstaff "},
        {&Art::ranged, "axis_arc banner_of_command banner_of_the_vanguard blood_totem_banner feather_fletching flicker_quiver "
                       "hawk_eye_bow hobbling_crossbow hunters_bow hunters_quiver kyoshi_fan_blade nation_banner nomad_glider "
                       "pack_banner rapid_cannon serpents_breath_bow spell_sling stormgale_bow undying_bow volley_bow "},
        {&Art::boots, "bastion_treads calm_path_sandals chi_boots current_striders duelist_treads gale_runners gale_striders "
                      "ghost_sandals heralds_boots ironclad_treads light_sandals lucid_sandals mauler_greaves mercury_treads "
                      "messenger_sandals mist_step_boots moonlit_sandals quicksilver_treads ravager_greaves seal_fur_boots "
                      "seer_treads sentinel_greaves sky_boots slippers_of_speed spellseeker_shoes spellstorm_shoes "
                      "spirit_roads_boots spirit_roads_boots_ii spirit_treads stalwart_treads stride_soles swamp_boots "
                      "swiftwind_treads tempered_greaves tempest_treads wayfarer_sandals wayfinder_soles whirlwind_treads "},
        {&Art::armour, "bastion_plate bramble_plate briar_mail briar_vest briarthorn_mail bulwark_pauldrons chain_vest "
                       "charging_plate clay_plate cloth_armour cracked_vest forest_bark_plate heartforged_plate hex_plate "
                       "hide_jerkin lamellar_plate mirror_cuirass mountain_warden_plate platinum_mail rhino_hide ringed_mail "
                       "scale_lamellar siege_cuirass warlord_plate winged_moonplate "},
        {&Art::mantle, "cloak_of_many_hands dancers_veil dew_cloak ember_cloak felt_cloak fire_lords_mantle frostbound_mantle "
                       "glacier_mantle lotus_cape mirror_cloak mist_cloak moss_mantle nimble_phantom_cloak phoenix_mantle "
                       "prowlers_mantle rootweave sage_robe scholars_shawl shimmer_cape silk_shawl spirit_cloak_of_rebirth "
                       "spirit_veil sunken_shroud wailing_veil wardmantle wardstone_cloak whisper_veil windbreaker "},
        {&Art::cuff, "blessed_wraps blood_armlet brawler_wraps bulwark_vambrace duelist_wraps duelists_wrap glacial_bracer "
                     "iron_bracer oak_bracers stonewall_bracer tidal_bracers triad_bracer wardens_bracers warriors_bracer "
                     "wet_wraps wide_stance_bracers wizards_armband "},
        {&Art::gauntlet, "blast_gauntlet brawler_gloves frostbound_gauntlet gamblers_knuckle gauntlet_of_resolve golden_palm "
                         "lightning_knuckles natures_hand quarry_gloves quickhand_gloves spellstrike_gauntlet titan_knuckle "
                         "titans_fist "},
        {&Art::shield, "ash_shield bark_shield beggars_buckler bulwark_buckler crimson_bulwark earth_kings_bulwark "
                       "frontline_shield gargoyle_husk glacier_guard light_pavise lion_turtle_scale squires_shield stout_buckler "
                       "stubborn_shell sunforged_aegis unyielding_shell wardens_buckler wooden_buckler "},
        {&Art::headdress, "adaptive_helm ancient_crown beastlord_helm comet_shard_crown copper_circlet crown_of_ages "
                          "crown_of_the_last_light feather_headdress fractured_crown fur_hat haunted_cowl helm_of_resolve "
                          "jade_diadem moon_tiara nobles_crown pointed_hat royal_regalia sage_circlet searing_crown tamers_helm "
                          "tempest_crown "},
        {&Art::mask, "berserker_mask gloaming_mask gloom_mask hungry_mask leech_mask monks_mask spirit_mask visage_of_spirits "
                     "wrathful_visage "},
        {&Art::strap, "bull_belt clearwater_sash colossus_girdle feather_sash fox_leather_band giants_belt mind_band ogre_band "
                      "quicksilver_thong rocket_girdle rune_bracelet stout_cord sumo_sash swift_band tidal_anklet "
                      "wellspring_band wind_ribbon windstep_anklet "},
        {&Art::scroll, "apprentices_scroll arcane_codex book_of_ancestors edict_scroll hexed_codex hourbound_codex "
                       "pathfinders_chart reapers_ledger siphon_tome wanderers_atlas war_manual wayfarer_scroll "},
        {&Art::herbs, "bamboo_shoots blood_orchid fading_bloom great_spirit_lotus greater_spirit_lotus healers_herbs "
                      "ironwood_twig leech_thorn seeds_of_calm silencing_orchid spirit_lotus spring_moss sun_mango vital_seed "
                      "withering_root "},
        {&Art::vial, "ash_urn chi_draught crimson_gourd cure_all_brew elixir_of_haste elixir_of_insight elixir_of_iron "
                     "elixir_of_might elixir_of_vigor flask_of_vigor flayers_flask healers_balm health_draught hunters_tonic "
                     "iron_elixir mana_tonic moonwell_vial red_draught revealing_dust rotbrew_draught soul_vial "
                     "spellweaver_elixir spirit_ash spirit_jar spirit_water_vial spiritual_water_flask sturdy_flask swift_tonic "
                     "water_tribe_gourd wrath_elixir "},
        {&Art::bowl, "burrowers_cup calm_tea crimson_thirst ember_chalice jasmine_tea lotus_broth mana_spring moon_cake "
                     "spirit_drinker thirsting_chalice "},
        {&Art::pouch, "gatherers_kit healers_tonic_bag mist_pouch reapers_pouch stonefeather_pouch swamp_pollen_bag "},
        {&Art::light, "censer_of_dawn dreamweaver_lantern purifying_bell sages_lantern scholars_lamp sentry_lantern spirit_bell "
                      "sun_brazier truth_lantern wisp_lantern "},
        {&Art::ward, "bulwark_idol dawnbringer_altar ember_idol gilded_statue_charm hexbrand_idol mending_totem owl_totem "
                     "ravenous_totem sky_idol statue_charm truth_totem wallbreaker_idol warding_totem watchful_totem "
                     "wellspring_idol "},
        {&Art::beads, "cleansing_beads monks_beads novices_prayer_beads rain_beads "},
        {&Art::stonework, "arcane_step_shard avatar_shard balance_gem binding_stone blink_shard chi_gem cinder_heart crimson_stone "
                          "despairing_frost dewdrop_tear eclipse_shard ember_gem frostbound_heart giants_heart glowing_pebble "
                          "heart_of_the_mountain hollow_stone hop_stone life_gem lodestone lotus_shard mind_prism moon_shard "
                          "moonstone_splinter mountain_step_shard piercing_prism prism_core quartz_chip rift_prism rift_stone "
                          "rootbound_heart ruby_heart rust_stone sage_pebble spark_shard storm_crystal swamp_spirit_stone "
                          "swift_step_shard truth_gem truth_stone twin_life_gem void_shard wardens_pebble watcher_stone "},
        {&Art::pendant, "avatar_seal beastcaller_charm bulwark_token charmers_bauble dandelion_charm dark_pact_seal "
                        "dodgers_talisman fire_and_stone_charm ghost_brooch inner_fire_charm jade_amulet locket_of_kindness "
                        "lucky_charm mercy_charm moon_pendant moonstone_charm mossy_charm oasis_pendant oath_token old_mint_seal "
                        "pact_sigil quickstep_charm sages_talisman scorching_signet seers_pendulum shade_amulet solar_locket "
                        "soulward_talisman spring_charm stone_and_wind_charm stone_will_charm tadpole_charm tidemind_locket "
                        "twin_path_charm unbowed_talisman vital_pendant wardstone_pendant wellspring_talisman wind_and_fire_charm "
                        "wind_step_charm withering_charm "},
        {&Art::band, "avatar_orb bone_ring clay_ring clear_sky_lens crescent_focus distant_lens ember_lens farseer_lens "
                     "fervor_orb frost_bead giant_turtle_ring glacier_eye guardian_orb guardian_sphere hollow_halo hollow_lens "
                     "hunters_sight lens_of_the_four_nations mages_focus moss_ring mote_of_insight prefects_ring prism_focus "
                     "regal_aegis_ring ring_of_vigor rotting_orb rune_focus second_wind_orb seers_lens spiral_orb spirit_eye "
                     "spirit_pearl squires_ring steadfast_ring stormtouched_orb tireless_eye veil_pearl void_lens void_orb "
                     "warriors_focus whisper_orb white_lotus_orb "},
        {&Art::chain, "binding_chains chain_rider gravebinder_chain spirit_net thorned_chain "},
        {&Art::creature, "ancient_badgermole_spirit badgermole_claw bloodied_fang bull_horn cinder_fang cinderclaw_pup "
                         "defiled_hydra eagle_hawk_song eclipse_fang ember_lizard_spirit fang_of_the_pack fang_trinket feral_hydra "
                         "flash_fang gale_hatchling gale_talon galewing guardian_horn harvest_horn leech_fang lion_turtle_blessing "
                         "maul_tooth messenger_falcon messenger_hawk mist_wraith_spirit mossback_seedling moth_wing serpent_fang "
                         "shapeshifters_fang shattering_fang shifting_jaw sky_bison_charm thirsty_fang venom_fang viper_fang "},
        {&Art::relic, "acrobats_toy balance_keeper battle_drum battle_hymn blood_rite chorus_drum cinderhex citadel_cracker "
                      "dawnbringer_sleigh echo_of_dawn echoing_rite eight_fold_core elders_pipe ember_sprite fallen_star "
                      "gale_relic ghost_pact guides_compass hourglass_charm hourglass_of_ages infernal_embrace loaded_dice "
                      "lotus_tile menders_mechanism phantom_reel radiant_seraph rattling_cage razorblood_rite rebels_brand "
                      "rift_seeker rune_fire_charge silverglow_dawn sleeping_curio smoldering_rite spirit_still starlit_drive "
                      "storm_feather storm_weaver summoners_catalyst sun_crest sundering_brand sundering_wedge time_disc "
                      "warriors_rite zephyr_wisp "},
    };
    static const auto catalogue = [] {
        std::map<S, Painter> result;
        for (auto group : groups)
            for (auto word : std::views::split(group.names, ' ')) {
                if (!word.empty() && !result.emplace(S(word), group.paint).second) throw std::runtime_error(string(S(word)));
            }
        return result;
    }();
    const auto it = catalogue.find(name);
    if (it == catalogue.end()) throw std::runtime_error("No artwork for " + string(name));
    (this->*it->second)();
    // Inherited art for related versions. Keep the two tiers and item families visually connected.
    if (id.starts_with("masterforged_") || id.ends_with("_(greater)") || id.ends_with("_(smite+)")) {
        for (int i : {-1, 1}) {
            begin(50, 50, 0, i, 1);
            path("M-43 45V23L-39 35 -31 36 -25 44Z", gil, ink, 1.8);
            gem(-38, 40, 4);
            end();
        }
    }
    if (id.ends_with("_(smite)")) {
        // A folded cinnabar ribbon distinguishes this ruleset from the core copy.
        path("M73 80L90 73 94 94 85 89 77 94Z", red, ink, 1.8);
        gem(84, 82, 6, gil);
    }
    if (id.ends_with("_(plain)")) {
        path("M6 8H23L14 12 10 23Z", paper, ink, 1.6);
    }
}
