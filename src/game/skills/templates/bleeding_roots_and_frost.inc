// [fin-bending] [U-614] bleeding; [U-59] the roots of bending and the cold
add("@bleeding_cut", "A close cut: the enemies hit bleed for 4 s (physical damage every second); more cuts, more bleeding (up to 5)", [](SkillDef& s) {
    s.kind = SkillKind::Cone, s.range = 280, s.width = 220, s.melee = true, s.cc = StatusKind::Bleed, s.cc_ms = 4'000, s.cc_val = 800;
});
add("@vine_snare", "A vine that holds the first enemy's feet (a plant root: fire frees it)", [](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.sub = SubElement::Wood, s.range = 850, s.width = 60, s.speed = 1'600, s.cc = StatusKind::PlantRoot, s.cc_ms = 1'200;
});
add("@frost_field", "Cold ground for 3 s: enemies on it are cooled (slowed); wet ones start freezing", [](SkillDef& s) {
    s.kind = SkillKind::Field, s.sub = SubElement::Ice, s.range = 600, s.radius = 200, s.dur_ms = 3'000, s.dmg = 15, s.dmg_rank = 7, s.ad = 0, s.ep = 10,
    s.cc = StatusKind::Cooling, s.cc_ms = 600, s.cc_val = 35;
});
