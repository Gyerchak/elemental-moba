// [fin-world] [U-686] water drawn with the mouse while the key is held
add("@drawn_whip", "A water whip: hold the key and its head follows the line you draw with the mouse, always at its own speed", [](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.sub = SubElement::Water, s.range = 1'300, s.width = 80, s.speed = 1'300, s.ad = 0, s.ep = 50, s.control = 1, s.draw_speed = 1;
});
add("@drawn_stream", "A stream of water: hold the key and it follows the mouse as fast as you move it (at most 1 200 a second) and waits where the mouse rests (3 s)",
    [](SkillDef& s) {
        s.kind = SkillKind::Bolt, s.sub = SubElement::Water, s.range = 1'800, s.width = 90, s.speed = 1'000, s.ad = 0, s.ep = 50, s.pierce = true,
        s.control = 1, s.draw_speed = 2, s.draw_cap = 1'200, s.draw_ms = 3'000;
    });
add("@drawn_ice_wall", "Hold the key and draw a line with the mouse: an ice wall rises along it when you let go", [](SkillDef& s) {
    s.kind = SkillKind::Wall, s.sub = SubElement::Ice, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.range = 700, s.width = 400, s.cast_ms = 0, s.dur_ms = 3'000,
    s.cd_ms = 16'000, s.control = 2;
});
