#!/usr/bin/env python3
"""[U-656] The Dota 2 shop items and neutral items as OUR OWN items (own names, own words; the mechanics follow the originals,
the numbers are scaled to this game). Claude idea data, after the public item lists (patch 7.41).

One shop row gives TWO items (rule 17):
  * the core version "<name>": only core stats and core actives, sold in the base game, not where the Dota-like section is on
    (ItemDef replaced_in);
  * the Dota-like version "<name> (Dota)": Dota's stats (attributes, mana, magic resistance, evasion …), its active (an item skill
    or a Dota-like use) and passive (ItemPassive), secret shop, charges, drops — sold only where the Dota-like section is on
    (ItemDef section). Items that make no sense without the section (wards, smoke, the scroll, the bottle …) have only it.
Neutral items are Dota-like only (5 tiers, dropped by jungle monsters).

    python3 tools/items/dota_items.py            writes src/core/items_dota.hpp, the Polish lines (lang/pl.txt, only missing
                                                 ones) and the icons (resourcepacks/default/icons/items, only missing ones)
Prices: Dota gold × 0.75 (rounded to 5). Stats in Dota units here, turned into this game's units below.
"""
import math, re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PRICE = 0.75
D = " (Dota)"

ROWS, NEUTRAL = [], []


def I(orig, en, pl, cost, stats="", parts=(), cat="misc", **x):
    ROWS.append(dict(orig=orig, en=en, pl=pl, cost=cost, stats=parse(stats), parts=list(parts), cat=cat, x=x))


def N(orig, en, pl, tier, stats="", **x):
    NEUTRAL.append(dict(orig=orig, en=en, pl=pl, tier=tier, stats=parse(stats), x=x))


def parse(s):
    out = {}
    for tok in s.split():
        k, v = tok.split(":")
        out[k] = float(v)
    return out

# ---------------------------------------------------------------- the shop: basics
c = "consumable"
I("Town Portal Scroll", "Wayfarer Scroll", "Zwój wędrowca", 100, cat=c, act=("tp", 0, 3000), ch=1, cons=1, cd=80, core=False)
I("Clarity", "Calm Tea", "Herbata spokoju", 50, cat=c, act=("drink", 0, 150, 25000), ch=1, cons=1)
I("Faerie Fire", "Ember Sprite", "Iskrzący duszek", 65, "dmg:2", cat=c, act=("drink", 85, 0, 0), ch=1, cons=1)
I("Smoke of Deceit", "Mist Pouch", "Sakiewka mgły", 50, cat=c, act=("smoke", 1200, 35000), ch=1, cons=1, core=False)
I("Observer Ward", "Owl Totem", "Sowi totem", 50, cat=c, act=("ward",), ch=1, cons=1, core=False)
I("Sentry Ward", "Truth Totem", "Totem prawdy", 50, cat=c, act=("sentry",), ch=1, cons=1, core=False)
I("Enchanted Mango", "Sun Mango", "Słoneczne mango", 65, "hpr:0.6", cat=c, act=("drink", 0, 100, 0), ch=1, cons=1)
I("Blood Grenade", "Crimson Gourd", "Szkarłatna tykwa", 50, cat=c, act=("skill", "Blood Bomb"), ch=1, cons=1, cd=1)
I("Healing Salve", "Healer's Balm", "Balsam uzdrowiciela", 100, cat=c, act=("drink", 400, 0, 8000), ch=1, cons=1)
I("Tango", "Bamboo Shoots", "Pędy bambusa", 90, cat=c, act=("tree", 7, 16000), ch=3, cons=1)
I("Dust of Appearance", "Spirit Ash", "Duchowy popiół", 80, cat=c, act=("reveal",), ch=2, cons=1, cd=1, core=False)
I("Bottle", "Water Tribe Gourd", "Tykwa Plemienia Wody", 675, cat=c, act=("bottle", 110, 70, 2500), ch=3, cd=1, core=False)
I("Aghanim's Shard", "Lion Turtle Scale", "Łuska Lwiego Żółwia", 1400, "amp:8 cdr:8", cat=c, act=("consume", 0), drop=1)
c = "attribute"
I("Iron Branch", "Ironwood Twig", "Gałązka żelaznego drzewa", 50, "all:1", cat=c)
I("Gauntlets of Strength", "Brawler Wraps", "Owijki zapaśnika", 140, "str:3", cat=c)
I("Slippers of Agility", "Light Sandals", "Lekkie sandały", 140, "agi:3", cat=c)
I("Mantle of Intelligence", "Scholar's Shawl", "Szal uczonego", 140, "int:3", cat=c)
I("Circlet", "Copper Circlet", "Miedziany diadem", 155, "all:2", cat=c)
I("Belt of Strength", "Sumo Sash", "Pas zapaśnika sumo", 450, "str:6", cat=c)
I("Band of Elvenskin", "Fox Leather Band", "Opaska z lisiej skóry", 450, "agi:6", cat=c)
I("Robe of the Magi", "Sage Robe", "Szata mędrca", 450, "int:6", cat=c)
I("Crown", "Noble's Crown", "Korona szlachcica", 450, "all:4", cat=c)
I("Ogre Axe", "Rhino Hide", "Skóra nosorożca", 1000, "str:10", cat=c)
I("Blade of Alacrity", "Swallow Blade", "Ostrze jaskółki", 1000, "agi:10", cat=c)
I("Staff of Wizardry", "Guru's Staff", "Laska guru", 1000, "int:10", cat=c)
I("Diadem", "Jade Diadem", "Nefrytowy diadem", 1000, "all:6", cat=c)
c = "equipment"
I("Quelling Blade", "Woodcutter's Hatchet", "Toporek drwala", 100, cat=c, act=("cut", 350), cd=4, pas=("MinionDamage", 15, 8))
I("Ring of Protection", "Clay Ring", "Gliniany pierścień", 175, "armor:2", cat=c)
I("Infused Raindrops", "Rain Beads", "Koraliki deszczu", 225, "mpr:0.8", cat=c, pas=("BarrierCharges", 1, 120, 20000))
I("Orb of Venom", "Viper Fang", "Żmijowy kieł", 250, cat=c, pas=("SlowOnHit", 12, 3, 2000))
I("Blight Stone", "Rust Stone", "Kamień rdzy", 300, cat=c, pas=("ArmorCut", 2, 0, 8000))
I("Orb of Frost", "Frost Bead", "Mroźny koralik", 270, cat=c, pas=("SlowOnHit", 15, 0, 1500))
I("Blades of Attack", "Twin Hooks", "Bliźniacze haki", 450, "dmg:9", cat=c)
I("Gloves of Haste", "Quickhand Gloves", "Rękawice szybkiej dłoni", 450, "as:20", cat=c)
I("Chainmail", "Chain Vest", "Kamizelka kolcza", 550, "armor:4", cat=c)
I("Quarterstaff", "Bo Staff", "Kij bo", 875, "dmg:10 as:10", cat=c)
I("Helm of Iron Will", "Helm of Resolve", "Hełm wytrwałości", 975, "armor:6 hpr:3", cat=c)
I("Broadsword", "Dao Sword", "Miecz dao", 1000, "dmg:15", cat=c)
I("Javelin", "Hunting Spear", "Oszczep myśliwski", 1100, "dmg:10", cat=c, pas=("ProcDamage", 70, 25))
I("Blitz Knuckles", "Lightning Knuckles", "Błyskawiczne kastety", 1000, "as:35", cat=c)
I("Claymore", "Broad Saber", "Szeroka szabla", 1350, "dmg:20", cat=c)
I("Mithril Hammer", "Meteor Iron Hammer", "Młot z meteorytowego żelaza", 1600, "dmg:24", cat=c)
I("Splintmail", "Scale Lamellar", "Zbroja łuskowa", 950, "armor:7", cat=c)
c = "misc"
I("Ring of Regen", "Moss Ring", "Mszysty pierścień", 175, "hpr:1.25", cat=c)
I("Sage's Mask", "Monk's Mask", "Maska mnicha", 175, "mpr:0.7", cat=c)
I("Magic Stick", "Charm Stick", "Patyczek uroku", 200, cat=c, act=("wand", 15, 15), cd=13, pas=("WandCharges", 10))
I("Wind Lace", "Wind Ribbon", "Wstążka wiatru", 250, "ms:20", cat=c)
I("Boots of Speed", "Messenger Sandals", "Sandały posłańca", 500, "ms:45", cat=c, boots=1)
I("Cloak", "Felt Cloak", "Filcowy płaszcz", 500, "mr:15", cat=c)
I("Shawl", "Silk Shawl", "Jedwabny szal", 450, "mr:10", cat=c)
I("Fluffy Hat", "Fur Hat", "Futrzana czapka", 250, "hp:125", cat=c)
I("Wizard Hat", "Pointed Hat", "Spiczasty kapelusz", 250, "mana:125", cat=c)
I("Morbid Mask", "Leech Mask", "Pijawcza maska", 900, "dmg:10 ls:15", cat=c)
I("Voodoo Mask", "Spirit Mask", "Duchowa maska", 650, "sls:10", cat=c)
I("Shadow Amulet", "Shade Amulet", "Amulet cienia", 1000, "as:20", cat=c, act=("shadow",), cd=7)
I("Gem of True Sight", "Truth Gem", "Klejnot prawdy", 900, cat=c, tsight=900, drop=2, core=False)
I("Ghost Scepter", "Spirit Wand", "Różdżka duchów", 1500, "all:5", cat=c, act=("skill", "Ghost Form"), cd=20)
I("Blink Dagger", "Blink Shard", "Odłamek przeskoku", 2250, cat=c, act=("skill", "Blink Step"), cd=15)
I("Chasm Stone", "Rift Stone", "Kamień szczeliny", 800, "aoe:40", cat=c)
c = "secret"
I("Ring of Health", "Ring of Vigor", "Pierścień wigoru", 700, "hpr:6.5", cat=c, sec=1)
I("Void Stone", "Hollow Stone", "Pusty kamień", 700, "mpr:1.75", cat=c, sec=1)
I("Energy Booster", "Chi Gem", "Klejnot chi", 800, "mana:250", cat=c, sec=1)
I("Vitality Booster", "Life Gem", "Klejnot życia", 1000, "hp:250", cat=c, sec=1)
I("Point Booster", "Balance Gem", "Klejnot równowagi", 1200, "hp:175 mana:175", cat=c, sec=1)
I("Talisman of Evasion", "Dodger's Talisman", "Talizman unikającego", 1300, "eva:15", cat=c, sec=1)
I("Platemail", "Lamellar Plate", "Zbroja płytowa", 1400, "armor:10", cat=c, sec=1)
I("Hyperstone", "Storm Crystal", "Kryształ burzy", 2000, "as:60", cat=c, sec=1)
I("Ultimate Orb", "Avatar Orb", "Kula Awatara", 2050, "all:10", cat=c, sec=1)
I("Demon Edge", "Spirit Edge", "Duchowe ostrze", 2200, "dmg:40", cat=c, sec=1)
I("Mystic Staff", "Mystic Bamboo Staff", "Mistyczna laska bambusowa", 2700, "int:25", cat=c, sec=1)
I("Reaver", "Badgermole Claw", "Pazur borsukokreta", 2800, "str:25", cat=c, sec=1)
I("Eaglesong", "Eagle-Hawk Song", "Pieśń orłojastrzębia", 2800, "agi:25", cat=c, sec=1)
I("Sacred Relic", "Ancient Relic Blade", "Ostrze pradawnej relikwii", 3500, "dmg:60", cat=c, sec=1)
I("Cornucopia", "Harvest Horn", "Róg obfitości", 1200, "hpr:5 mpr:2 dmg:5", cat=c, sec=1)
I("Tiara of Selemene", "Moon Tiara", "Księżycowa tiara", 1800, "mpr:3.5", cat=c, sec=1)
I("Ring of Tarrasque", "Giant Turtle Ring", "Pierścień olbrzymiego żółwia", 1700, "hpr:12", cat=c, sec=1)

# ---------------------------------------------------------------- the shop: upgrades
c = "accessory"
I("Magic Wand", "Charm Wand", "Różdżka uroku", 450, "all:2", ["Magic Stick", "Iron Branch", "Iron Branch"], c, act=("wand", 15, 15), cd=13, pas=("WandCharges", 20))
I("Bracer", "Warrior's Bracer", "Karwasz wojownika", 505, "str:5 agi:2 int:2 hpr:1", ["Circlet", "Gauntlets of Strength"], c)
I("Wraith Band", "Swift Band", "Opaska zwinności", 505, "agi:5 str:2 int:2 as:5", ["Circlet", "Slippers of Agility"], c)
I("Null Talisman", "Sage's Talisman", "Talizman mędrca", 505, "int:5 str:2 agi:2 mpr:0.6", ["Circlet", "Mantle of Intelligence"], c)
I("Soul Ring", "Bone Ring", "Kościany pierścień", 680, "str:6 armor:2", ["Gauntlets of Strength", "Ring of Protection"], c, act=("drink", -170, 170, 0), cd=25)
I("Power Treads", "Spirit Treads", "Duchowe trzewiki", 1400, "ms:45 as:25", ["Boots of Speed", "Gloves of Haste", "Belt of Strength"], c, boots=1,
  act=("toggle", 3, 0), toggle="str:10 agi:10 int:10")
I("Phase Boots", "Mist Step Boots", "Buty mglistego kroku", 1500, "ms:45 dmg:18 armor:4", ["Boots of Speed", "Chainmail", "Blades of Attack"], c, boots=1,
  act=("skill", "Phase Rush"), cd=8)
I("Oblivion Staff", "Hermit's Staff", "Laska pustelnika", 1625, "int:10 as:10 mpr:1.25 dmg:15", ["Quarterstaff", "Sage's Mask", "Robe of the Magi"], c)
I("Perseverance", "Steadfast Ring", "Pierścień wytrwałości", 1700, "hpr:6.5 mpr:2.25 dmg:10", ["Ring of Health", "Void Stone"], c)
I("Mask of Madness", "Berserker Mask", "Maska berserkera", 1900, "dmg:10 as:15 ls:15", ["Morbid Mask", "Quarterstaff"], c, act=("skill", "Madness"), cd=16)
I("Hand of Midas", "Golden Palm", "Złota dłoń", 2200, "as:30", ["Gloves of Haste"], c, act=("midas", 160, 100), cd=90)
I("Helm of the Dominator", "Tamer's Helm", "Hełm poskramiacza", 2400, "all:6 armor:5 hpr:4", ["Helm of Iron Will", "Crown"], c, act=("skill", "Dominate"), cd=45)
I("Boots of Travel", "Spirit Roads Boots", "Buty duchowych szlaków", 2500, "ms:100", ["Boots of Speed"], c, boots=1, act=("tp", 1, 3000), cd=45, core=False)
I("Boots of Travel 2", "Spirit Roads Boots II", "Buty duchowych szlaków II", 4500, "ms:110 all:6", ["Boots of Travel"], c, boots=1, act=("tp", 1, 2000), cd=40, core=False)
I("Moon Shard", "Moonstone Splinter", "Drzazga księżycowego kamienia", 4000, "as:140", ["Hyperstone", "Hyperstone"], c, act=("consume", 40))
I("Falcon Blade", "Hawk Blade", "Jastrzębie ostrze", 1125, "dmg:14 hp:175 mpr:1.8", ["Fluffy Hat", "Sage's Mask", "Blades of Attack"], c)
I("Orb of Corrosion", "Rotting Orb", "Kula zgnilizny", 1000, "hp:125", ["Orb of Venom", "Blight Stone", "Fluffy Hat"], c, pas=("ArmorCut", 3, 0, 3000))
I("Poor Man's Shield", "Beggar's Buckler", "Puklerz żebraka", 950, "agi:6 block:20 blockch:100", ["Slippers of Agility", "Ring of Protection"], c)
I("Helm of the Overlord", "Beastlord Helm", "Hełm władcy bestii", 6000, "all:12 armor:8 hpr:8 ls:10", ["Helm of the Dominator", "Vladmir's Offering"], c,
  act=("skill", "Dominate II"), cd=45)
c = "support"
I("Ring of Basilius", "Prefect's Ring", "Pierścień prefekta", 425, "mpr:1.5 armor:2", ["Sage's Mask", "Ring of Protection"], c, aura=1200)
I("Buckler", "Wooden Buckler", "Drewniany puklerz", 425, "armor:2", ["Ring of Protection", "Iron Branch"], c, aura=1200)
I("Headdress", "Feather Headdress", "Pióropusz", 425, "hpr:2.5", ["Ring of Regen", "Iron Branch"], c, aura=1200)
I("Urn of Shadows", "Ash Urn", "Urna popiołów", 880, "mpr:1.4 str:2 armor:2", ["Sage's Mask", "Circlet", "Ring of Protection"], c,
  act=("skill", "Urn Gaze"), cd=7, pas=("KillCharges", 10))
I("Tranquil Boots", "Calm Path Sandals", "Sandały spokojnej ścieżki", 925, "ms:55 hpr:6", ["Boots of Speed", "Ring of Regen", "Wind Lace"], c, boots=1)
I("Arcane Boots", "Chi Boots", "Buty chi", 1400, "ms:45 mana:250", ["Boots of Speed", "Energy Booster"], c, boots=1, act=("drink", 0, 175, 0), cd=55)
I("Mekansm", "Mender's Mechanism", "Mechanizm uzdrowiciela", 1775, "armor:4 hpr:2.5", ["Headdress", "Chainmail"], c, act=("skill", "Mending Wave"), cd=50)
I("Vladmir's Offering", "Blood Totem Banner", "Sztandar krwawego totemu", 2250, "armor:3 mpr:1.5 ls:15 dmg:12", ["Ring of Basilius", "Buckler", "Morbid Mask"], c, aura=1200)
I("Holy Locket", "Locket of Kindness", "Medalion dobroci", 2250, "hp:300 healamp:20 mana:250", ["Magic Wand", "Energy Booster", "Headdress"], c,
  act=("wand", 15, 15), cd=13, pas=("WandCharges", 20))
I("Spirit Vessel", "Spirit Jar", "Dzban duchów", 2780, "hp:250 mpr:1.5 str:2 armor:2", ["Urn of Shadows", "Vitality Booster"], c,
  act=("skill", "Vessel Gaze"), cd=7, pas=("KillCharges", 10))
I("Pipe of Insight", "Elder's Pipe", "Fajka starszyzny", 3725, "hpr:8 mr:30", ["Headdress", "Cloak", "Ring of Regen"], c, act=("skill", "Insight Barrier"), cd=60)
I("Guardian Greaves", "Sentinel Greaves", "Nagolenniki strażnika", 4950, "ms:45 armor:4 mana:250 hpr:4", ["Mekansm", "Arcane Boots", "Buckler"], c, boots=1,
  act=("skill", "Warden's Mend"), cd=40)
I("Drum of Endurance", "Battle Drum", "Bęben bitewny", 1650, "str:7 int:7 ms:20", ["Wind Lace", "Belt of Strength", "Robe of the Magi"], c,
  act=("skill", "War Drums"), cd=30)
I("Boots of Bearing", "Herald's Boots", "Buty herolda", 4275, "ms:55 str:8 int:8 hpr:6", ["Drum of Endurance", "Tranquil Boots"], c, boots=1,
  act=("skill", "War Drums"), cd=30)
I("Pavise", "Light Pavise", "Lekki pawęż", 1400, "armor:4 hp:175 mpr:1", ["Ring of Protection", "Fluffy Hat", "Shawl"], c, act=("skill", "Bulwark Shell"), cd=18)
I("Solar Crest", "Sun Crest", "Słoneczny herb", 2650, "armor:5 all:5 mpr:1", ["Pavise", "Crown"], c, act=("skill", "Valour Sign"), cd=15)
I("Wraith Pact", "Ghost Pact", "Pakt duchów", 3700, "armor:3 ls:15 hp:175 mana:175", ["Vladmir's Offering", "Point Booster"], c, aura=1200,
  act=("skill", "Pact Totem"), cd=50)
I("Essence Distiller", "Spirit Still", "Duchowy destylator", 1775, "armor:4 mana:125 mpr:1.5", ["Urn of Shadows", "Chainmail", "Wizard Hat"], c,
  act=("skill", "Essence Mist"), cd=7, pas=("KillCharges", 10))
I("Glimmer Cape", "Shimmer Cape", "Migotliwa peleryna", 1950, "mr:20 as:20", ["Shadow Amulet", "Shawl"], c, act=("skill", "Glimmer Veil"), cd=14)
I("Force Staff", "Wind Staff", "Laska wiatru", 2200, "int:10 hp:175", ["Staff of Wizardry", "Fluffy Hat"], c, act=("skill", "Push Staff"), cd=19)
c = "magical"
I("Veil of Discord", "Whisper Veil", "Zasłona szeptów", 1725, "all:6 armor:3 mpr:1.5", ["Crown", "Ring of Basilius"], c, act=("skill", "Discord Veil"), cd=20)
I("Aether Lens", "Clear Sky Lens", "Soczewka czystego nieba", 2275, "range:225 mana:300 mpr:2.5", ["Energy Booster", "Void Stone"], c)
I("Witch Blade", "Hex Blade", "Ostrze klątwy", 2600, "int:12 as:35 armor:6", ["Blitz Knuckles", "Robe of the Magi", "Chainmail"], c, pas=("SlowOnHit", 25, 30, 3000))
I("Eul's Scepter of Divinity", "Tornado Scepter", "Berło tornada", 2625, "int:10 ms:20 mpr:2.5", ["Staff of Wizardry", "Void Stone", "Wind Lace"], c,
  act=("skill", "Tempest Lift"), cd=23)
I("Rod of Atos", "Binding Rod", "Wiążąca różdżka", 2250, "int:12 hp:200 all:4", ["Staff of Wizardry", "Crown"], c, act=("skill", "Chain Root"), cd=18)
I("Dagon", "Fire Lance I", "Lanca ognia I", 2750, "int:14 all:6", ["Staff of Wizardry", "Crown"], c, act=("skill", "Searing Beam I"), cd=35)
I("Dagon 2", "Fire Lance II", "Lanca ognia II", 4000, "int:16 all:7", ["Dagon"], c, act=("skill", "Searing Beam II"), cd=32)
I("Dagon 3", "Fire Lance III", "Lanca ognia III", 5250, "int:18 all:8", ["Dagon 2"], c, act=("skill", "Searing Beam III"), cd=29)
I("Dagon 4", "Fire Lance IV", "Lanca ognia IV", 6500, "int:20 all:9", ["Dagon 3"], c, act=("skill", "Searing Beam IV"), cd=26)
I("Dagon 5", "Fire Lance V", "Lanca ognia V", 7750, "int:22 all:10", ["Dagon 4"], c, act=("skill", "Searing Beam V"), cd=23)
I("Orchid Malevolence", "Silencing Orchid", "Orchidea ciszy", 3275, "int:15 as:30 dmg:30 mpr:3", ["Oblivion Staff", "Claymore?"], c, act=("skill", "Silent Thorn"), cd=18)
I("Bloodthorn", "Blood Orchid", "Krwawa orchidea", 6800, "int:20 as:60 dmg:45 mpr:3 crit:20 critdmg:20", ["Orchid Malevolence", "Hyperstone", "Crystalys"], c,
  act=("skill", "Blood Thorn"), cd=15)
I("Octarine Core", "Eight-Fold Core", "Rdzeń ośmiu ścieżek", 4800, "hp:425 mana:725 cdr:25 range:225", ["Soul Booster", "Aether Lens"], c)
I("Scythe of Vyse", "Critter Sickle", "Sierp przemiany", 5675, "int:35 mpr:8 all:10", ["Mystic Staff", "Ultimate Orb", "Void Stone"], c, act=("skill", "Hexing Bolt"),
  core_act=("skill", "Binding Gaze"), cd=20)
I("Gleipnir", "Spirit Net", "Duchowa sieć", 5750, "dmg:30 int:18 all:6 hp:200", ["Rod of Atos", "Maelstrom"], c, act=("skill", "Gleaming Net"), cd=18)
I("Wind Waker", "Gale Scepter", "Berło wichury", 6825, "int:35 ms:30 mpr:4", ["Eul's Scepter of Divinity", "Mystic Staff"], c, act=("skill", "Gale Shelter"), cd=18)
I("Ethereal Blade", "Ether Blade", "Ostrze eteru", 5375, "agi:40 all:6", ["Eaglesong", "Ghost Scepter"], c, act=("skill", "Ether Blast"), cd=20)
I("Refresher Orb", "Second Wind Orb", "Kula drugiego oddechu", 5000, "hpr:13 mpr:6", ["Perseverance", "Perseverance"], c, act=("refresh",), cd=180, one=1, core=False)
I("Aghanim's Scepter", "Lion Turtle Scepter", "Berło Lwiego Żółwia", 4200, "all:10 hp:175 mana:175", ["Point Booster", "Ogre Axe", "Blade of Alacrity"], c,
  scepter=1, one=1)
I("Aghanim's Blessing", "Lion Turtle Blessing", "Błogosławieństwo Lwiego Żółwia", 5800, "all:10 hp:175 mana:175", ["Aghanim's Scepter"], c, scepter=1,
  act=("consume", 0), drop=1, core=False)
I("Phylactery", "Soul Vial", "Fiolka duszy", 2600, "all:7 hp:200 mana:200 amp:6", ["Point Booster", "Diadem"], c)
I("Khanda", "Spellcut Blade", "Ostrze przecinające zaklęcia", 5100, "all:8 hp:300 mana:300 amp:12 crit:10", ["Phylactery", "Tiara of Selemene"], c)
I("Parasma", "Corroding Wand", "Żrąca różdżka", 5650, "int:30 as:40 armor:6 amp:10", ["Witch Blade", "Mystic Staff"], c, pas=("SlowOnHit", 30, 45, 4000))
I("Crella's Crozier", "Shepherd's Crook", "Kostur pasterza", 4800, "all:8 hp:300 mana:300", ["Ghost Scepter", "Soul Booster"], c,
  act=("skill", "Crozier Veil"), cd=24, pas=("RegenCutAura", 30, 0, 0, 700))
I("Meteor Hammer", "Comet Hammer", "Młot komety", 2850, "str:10 int:10 hpr:6.5 mpr:2.25", ["Perseverance", "Crown"], c, act=("skill", "Meteor Fall"), cd=24)
c = "armor"
I("Vanguard", "Frontline Shield", "Tarcza pierwszej linii", 1700, "hp:250 hpr:7 block:50 blockch:60", ["Ring of Health", "Vitality Booster"], c)
I("Blade Mail", "Bramble Plate", "Zbroja z cierni", 2100, "dmg:28 armor:6 int:10", ["Broadsword", "Chainmail", "Splintmail?"], c,
  act=("reflect", 80, 4500), cd=25, pas=("DamageReturn", 20, 80))
I("Aeon Disk", "Time Disc", "Dysk czasu", 3000, "hp:250 mana:250 sr:10", ["Vitality Booster", "Energy Booster"], c, pas=("AutoShield", 0, 70, 2500))
I("Soul Booster", "Twin Life Gem", "Podwójny klejnot życia", 3000, "hp:425 mana:425 hpr:2", ["Vitality Booster", "Energy Booster", "Point Booster"], c)
I("Crimson Guard", "Crimson Bulwark", "Szkarłatny bastion", 3725, "hp:250 hpr:8 armor:6 block:60 blockch:60", ["Vanguard", "Helm of Iron Will"], c,
  act=("skill", "Crimson Ward"), cd=40)
I("Lotus Orb", "White Lotus Orb", "Kula Białego Lotosu", 3850, "armor:10 hpr:6.5 mpr:4 mana:250", ["Perseverance", "Platemail", "Energy Booster"], c,
  act=("skill", "Lotus Reflection"), cd=15)
I("Black King Bar", "Avatar Seal", "Pieczęć Awatara", 4050, "str:10 dmg:24", ["Ogre Axe", "Mithril Hammer"], c, act=("immune",), cd=70, one=1)
I("Hurricane Pike", "Storm Pike", "Włócznia burzy", 4450, "agi:15 int:13 str:13 hp:200", ["Force Staff", "Dragon Lance"], c, act=("skill", "Gale Pike"), cd=19)
I("Linken's Sphere", "Guardian Sphere", "Kula strażnika", 4800, "all:15 hpr:6.5 mpr:4", ["Ultimate Orb", "Perseverance"], c, pas=("SpellBlock", 0, 0, 14000))
I("Manta Style", "Mirror Cloak", "Lustrzany płaszcz", 4650, "str:10 agi:26 int:10 as:12 mspct:8", ["Yasha", "Ultimate Orb"], c, act=("skill", "Mirror Images"), cd=30)
I("Shiva's Guard", "Glacier Guard", "Lodowcowa straż", 5175, "armor:15 int:30", ["Platemail", "Mystic Staff"], c, act=("skill", "Frost Nova Ring"), cd=30)
I("Heart of Tarrasque", "Giant's Heart", "Serce olbrzyma", 5000, "str:40 hp:400", ["Reaver", "Vitality Booster", "Ring of Tarrasque"], c, pas=("MaxHpRegen", 160, 0, 5000))
I("Assault Cuirass", "Siege Cuirass", "Kirys oblężniczy", 5125, "as:30 armor:10", ["Platemail", "Hyperstone", "Buckler"], c, aura=1200,
  pas=("EnemyArmorAura", 5, 0, 0, 1200))
I("Bloodstone", "Crimson Stone", "Szkarłatny kamień", 4400, "hp:450 mana:450 sls:15 amp:8", ["Soul Booster", "Voodoo Mask"], c, act=("skill", "Blood Pact"), cd=30)
I("Consecrated Wraps", "Blessed Wraps", "Poświęcone owijki", 2600, "mr:20 hp:250 str:6 agi:6 int:6", ["Vitality Booster", "Shawl", "Crown"], c,
  pas=("BarrierCharges", 5, 60, 3000))
c = "weapon"
I("Crystalys", "Crystal Edge", "Kryształowa klinga", 2000, "dmg:20 crit:30 critdmg:20", ["Broadsword", "Blades of Attack"], c)
I("Armlet of Mordiggian", "Blood Armlet", "Krwawy naramiennik", 2500, "dmg:15 as:25 armor:6 hpr:5", ["Helm of Iron Will", "Gloves of Haste", "Blades of Attack"], c,
  act=("toggle", 0, 45), toggle="str:25", core_act=None)
I("Skull Basher", "Stone Cudgel", "Kamienna pałka", 2875, "dmg:25 str:10 bash:25 bashms:1500 bashdmg:70", ["Mithril Hammer", "Belt of Strength"], c)
I("Shadow Blade", "Phantom Blade", "Widmowe ostrze", 3000, "dmg:25 as:35", ["Shadow Amulet", "Blitz Knuckles"], c, act=("shadow",), cd=25)
I("Desolator", "Ruin Blade", "Ostrze ruiny", 3500, "dmg:50", ["Mithril Hammer", "Mithril Hammer"], c, pas=("ArmorCut", 6, 0, 7000))
I("Battle Fury", "Storm Axe", "Topór burzy", 4100, "dmg:50 hpr:7.5 mpr:2.75", ["Demon Edge", "Perseverance", "Quelling Blade"], c, act=("cut", 350), cd=4,
  pas=("Cleave", 50, 0, 0, 300))
I("Nullifier", "Unweaving Spike", "Kolec rozplatający", 4375, "dmg:80 armor:6 hpr:6", ["Sacred Relic", "Helm of Iron Will"], c, act=("skill", "Null Seal"), cd=13)
I("Monkey King Bar", "Trickster's Rod", "Kij psotnika", 4700, "dmg:40 as:45 truestrike:1", ["Demon Edge", "Javelin", "Blitz Knuckles"], c, pas=("ProcDamage", 70, 75))
I("Butterfly", "Moth Wing", "Skrzydło ćmy", 5450, "agi:35 dmg:25 as:30 eva:35", ["Eaglesong", "Talisman of Evasion", "Quarterstaff"], c)
I("Radiance", "Sun Brazier", "Słoneczny kocioł", 4700, "dmg:60 eva:10", ["Sacred Relic"], c, pas=("BurnAura", 60, 0, 0, 700))
I("Daedalus", "Labyrinth Blade", "Ostrze labiryntu", 5100, "dmg:88 crit:30 critdmg:50", ["Crystalys", "Demon Edge"], c)
I("Silver Edge", "Silver Ghost Blade", "Srebrne widmowe ostrze", 5450, "dmg:52 as:40 crit:20 critdmg:20", ["Shadow Blade", "Crystalys"], c, act=("shadow",), cd=20)
I("Divine Rapier", "Spirit World Rapier", "Rapier Świata Duchów", 5600, "dmg:350", ["Sacred Relic", "Demon Edge"], c, drop=2, core=False)
I("Abyssal Blade", "Abyss Cudgel", "Pałka otchłani", 6250, "dmg:25 str:10 hp:250 hpr:7 block:50 blockch:60 bash:25 bashms:1500 bashdmg:70",
  ["Skull Basher", "Vanguard"], c, act=("skill", "Abyss Strike"), cd=35)
I("Revenant's Brooch", "Ghost Brooch", "Upiorna brosza", 3200, "dmg:30 int:12 sls:10", ["Mystic Staff", "Voodoo Mask"], c, act=("skill", "Revenant Touch"), cd=25)
I("Disperser", "Scatter Blade", "Rozpraszające ostrze", 6100, "agi:30 int:15 dmg:20 mbreak:50", ["Diffusal Blade", "Eaglesong"], c, act=("skill", "Disperse"), cd=15)
c = "armament"
I("Kaya", "Inner Fire Charm", "Amulet wewnętrznego ognia", 2050, "int:16 amp:10 mpr:1", ["Staff of Wizardry", "Robe of the Magi"], c)
I("Sange", "Stone Will Charm", "Amulet kamiennej woli", 2050, "str:16 sr:10 slowr:15 healamp:10", ["Ogre Axe", "Belt of Strength"], c)
I("Yasha", "Wind Step Charm", "Amulet wietrznego kroku", 2050, "agi:16 as:10 mspct:6", ["Blade of Alacrity", "Band of Elvenskin"], c)
I("Kaya and Sange", "Fire and Stone Charm", "Amulet ognia i kamienia", 4100, "str:16 int:16 amp:12 sr:12 hpr:3 healamp:15", ["Kaya", "Sange"], c)
I("Sange and Yasha", "Stone and Wind Charm", "Amulet kamienia i wiatru", 4100, "str:16 agi:16 as:12 mspct:8 sr:16 slowr:20", ["Sange", "Yasha"], c)
I("Yasha and Kaya", "Wind and Fire Charm", "Amulet wiatru i ognia", 4100, "agi:16 int:16 as:12 mspct:8 amp:12", ["Yasha", "Kaya"], c)
I("Dragon Lance", "Dragon Spear", "Smocza włócznia", 1900, "str:13 agi:13", ["Ogre Axe", "Band of Elvenskin"], c)
I("Echo Sabre", "Twin Echo Sword", "Miecz podwójnego echa", 2700, "str:12 int:10 as:10 mpr:1.75 dmg:15 dhit:100", ["Ogre Axe", "Oblivion Staff"], c)
I("Maelstrom", "Thunder Hammer", "Grzmiący młot", 2950, "dmg:24 chain:120", ["Javelin", "Mithril Hammer"], c)
I("Diffusal Blade", "Draining Blade", "Wysysające ostrze", 2500, "agi:15 int:6 mbreak:40", ["Blade of Alacrity", "Robe of the Magi"], c,
  act=("skill", "Inhibit Bolt"), cd=15)
I("Heaven's Halberd", "Sky Halberd", "Podniebna halabarda", 3400, "str:20 sr:16 eva:20 dmg:15", ["Sange", "Talisman of Evasion"], c,
  act=("skill", "Disarming Halberd"), cd=18)
I("Mage Slayer", "Bender Breaker", "Pogromca magów", 2825, "mr:25 as:30 int:10 dmg:10", ["Cloak", "Oblivion Staff"], c)
I("Satanic", "Hungering Blade", "Wygłodniałe ostrze", 5050, "str:25 dmg:25 ls:25", ["Morbid Mask", "Reaver", "Claymore"], c, act=("skill", "Blood Feast"), cd=30)
I("Eye of Skadi", "Glacier Eye", "Oko lodowca", 5300, "all:22 hp:220 mana:220 grievous:40", ["Ultimate Orb", "Ultimate Orb", "Point Booster"], c,
  pas=("SlowOnHit", 20, 0, 3000))
I("Mjollnir", "Storm Hammer", "Młot burzy", 5450, "dmg:24 as:70 chain:180", ["Maelstrom", "Hyperstone"], c, act=("skill", "Static Shell"), cd=35)
I("Overwhelming Blink", "Mountain Step Shard", "Odłamek górskiego kroku", 6800, "str:25 hp:400", ["Blink Dagger", "Reaver"], c, act=("skill", "Crushing Step"), cd=15)
I("Swift Blink", "Swift Step Shard", "Odłamek szybkiego kroku", 6800, "agi:25 dmg:20", ["Blink Dagger", "Eaglesong"], c, act=("skill", "Swift Step"), cd=15)
I("Arcane Blink", "Arcane Step Shard", "Odłamek tajemnego kroku", 6800, "int:25 mpr:3 cdr:10", ["Blink Dagger", "Mystic Staff"], c, act=("skill", "Arcane Step"), cd=15)
I("Harpoon", "Whaling Harpoon", "Harpun wielorybniczy", 4700, "str:14 agi:10 int:16 dmg:14 mpr:3.5 dhit:100", ["Echo Sabre", "Diadem"], c,
  act=("skill", "Grappling Spear"), cd=19)
I("Specialist's Array", "Volley Bow", "Łuk salwy", 2550, "dmg:20 agi:15", ["Blade of Alacrity", "Broadsword"], c, pas=("ExtraShots", 50, 25, 0, 600))
I("Hydra's Breath", "Serpent's Breath Bow", "Łuk wężowego oddechu", 5900, "dmg:35 agi:30 as:20", ["Specialist's Array", "Eaglesong"], c, pas=("PoisonMaxHp", 150, 0, 3000))

# ---------------------------------------------------------------- neutral items (Dota-like only): 5 tiers
N("Chipped Vest", "Cracked Vest", "Popękana kamizelka", 1, "hpr:3", pas=("DamageReturn", 10, 10))
N("Possessed Mask", "Hungry Mask", "Głodna maska", 1, "ls:6 dmg:4")
N("Occult Bracelet", "Rune Bracelet", "Runiczna bransoleta", 1, "mana:120 mpr:1")
N("Duelist Gloves", "Duelist Wraps", "Owijki pojedynkowicza", 1, "as:20 dmg:4")
N("Pollywog Charm", "Tadpole Charm", "Amulet kijanki", 1, "mpr:1.5 hpr:1.5")
N("Kobold Cup", "Burrower's Cup", "Kubek kopacza", 1, "ms:20 mspct:4")
N("Dormant Curio", "Sleeping Curio", "Uśpiona osobliwość", 1, "all:2")
N("Weighted Dice", "Loaded Dice", "Obciążone kości", 1, "crit:8 critdmg:30")
N("Ash Legion Shield", "Ash Shield", "Popielna tarcza", 1, "armor:3 block:15 blockch:100")
N("Stonefeather Satchel", "Stonefeather Pouch", "Sakwa kamiennego pióra", 1, "hp:100 mana:100")
N("Forager's Kit", "Gatherer's Kit", "Zestaw zbieracza", 1, "hpr:2 hp:75")
N("Dagger of Ristul", "Bone Dagger", "Kościany sztylet", 1, "dmg:12 hp:-50")
N("Tumbler's Toy", "Acrobat's Toy", "Zabawka akrobaty", 2, "ms:25 eva:6")
N("Seeds of Serenity", "Seeds of Calm", "Nasiona spokoju", 2, "hpr:4 healamp:10")
N("Defiant Shell", "Stubborn Shell", "Uparta muszla", 2, "armor:5", pas=("DamageReturn", 15, 15))
N("Mana Draught", "Chi Draught", "Napój chi", 2, "mana:200 mpr:2")
N("Crippling Crossbow", "Hobbling Crossbow", "Kusza kulawizny", 2, "dmg:10", pas=("SlowOnHit", 20, 0, 1500))
N("Searing Signet", "Scorching Signet", "Parzący sygnet", 2, "amp:6", pas=("BurnAura", 15, 0, 0, 350))
N("Cloak of Flames", "Ember Cloak", "Żarowy płaszcz", 3, "armor:4", pas=("BurnAura", 30, 0, 0, 450))
N("Psychic Headband", "Mind Band", "Opaska umysłu", 3, "int:10 range:100")
N("Stormcrafter", "Storm Weaver", "Tkacz burz", 3, "ms:30 mspct:4", pas=("ProcDamage", 60, 20))
N("Unrelenting Eye", "Tireless Eye", "Niestrudzone oko", 3, "sr:20 slowr:20")
N("Gunpowder Gauntlet", "Blast Gauntlet", "Wybuchowa rękawica", 3, "dmg:15 hp:150", pas=("ProcDamage", 90, 15))
N("Serrated Shiv", "Jagged Shiv", "Ząbkowany nóż", 3, "as:20", pas=("PoisonMaxHp", 100, 0, 1000))
N("Jidi Pollen Bag", "Swamp Pollen Bag", "Woreczek bagiennego pyłku", 3, "hp:200", pas=("RegenCutAura", 25, 0, 0, 500))
N("Spellslinger", "Spell Sling", "Proca zaklęć", 3, "amp:8 mpr:2")
N("Partisan's Brand", "Rebel's Brand", "Piętno buntownika", 3, "dmg:15 as:15")
N("Dandelion Amulet", "Dandelion Charm", "Mniszkowy amulet", 4, "mr:20 hp:250", pas=("BarrierCharges", 3, 100, 6000))
N("Rattlecage", "Rattling Cage", "Grzechocząca klatka", 4, "armor:8", pas=("DamageReturn", 20, 20))
N("Giant's Maul", "Titan's Mallet", "Młot tytana", 4, "str:15 dmg:25 bash:12 bashms:900 bashdmg:40")
N("Metamorphic Mandible", "Shifting Jaw", "Zmienna szczęka", 4, "all:10 ls:8")
N("Idol of Scree'auk", "Sky Idol", "Podniebny idol", 4, "eva:20 ms:30")
N("Flayer's Bota", "Flayer's Flask", "Bukłak obdzieracza", 4, "dmg:20 hp:250 hpr:5")
N("Prophet's Pendulum", "Seer's Pendulum", "Wahadło jasnowidza", 4, "cdr:15 mana:250")
N("Enchanter's Bauble", "Charmer's Bauble", "Błyskotka czarodzieja", 4, "amp:12 int:12")
N("Conjurer's Catalyst", "Summoner's Catalyst", "Katalizator przywoływacza", 4, "amp:10 sls:10")
N("Book of the Dead", "Book of Ancestors", "Księga przodków", 5, "all:15 hp:300")
N("Fallen Sky", "Fallen Star", "Spadła gwiazda", 5, "str:20 int:20 hpr:10")
N("Minotaur Horn", "Bull Horn", "Byczy róg", 5, "str:25 sr:25")
N("Witchbane", "Spellbane", "Zmora zaklęć", 5, "mr:30 int:15 as:30")
N("Dezun Bloodrite", "Blood Rite", "Krwawy obrzęd", 5, "ls:20 sls:20 dmg:30")
N("Divine Regalia", "Royal Regalia", "Królewskie insygnia", 5, "all:20 dmg:30 amp:15")
N("Riftshadow Prism", "Rift Prism", "Pryzmat szczeliny", 5, "agi:30 eva:15 crit:15 critdmg:50")
N("Harmonizer", "Balance Keeper", "Strażnik równowagi", 5, "all:12 cdr:20 mpr:4")


# ---------------------------------------------------------------- turning Dota stats into this game's numbers
def dota_version(st):
    """Dota-like: Dota's own stats (game units: hundredths). Returns (fields, more)."""
    f, more = {}, []
    a = st.get("all", 0)
    for key, name in (("str", "Strength"), ("agi", "Agility"), ("int", "Intelligence")):
        if st.get(key, 0) + a: more.append((name, round((st.get(key, 0) + a) * 100)))
    put = lambda k, v: v and f.__setitem__(k, f.get(k, 0) + round(v))
    put("attack", st.get("dmg", 0) * 100)
    put("attack_speed", st.get("as", 0) * 100)
    put("defence", st.get("armor", 0) * 500)
    put("health", st.get("hp", 0) * 100)
    put("move_speed", st.get("ms", 0) * 60)
    put("move_speed_pct", st.get("mspct", 0) * 100)
    put("lifesteal", st.get("ls", 0) * 100)
    put("spellvamp", st.get("sls", 0) * 100)
    put("skill_amp", st.get("amp", 0) * 100)
    put("skill_range", st.get("range", 0) * 100)
    put("skill_radius", st.get("aoe", 0) * 100)
    put("tenacity", st.get("sr", 0) * 100)
    put("slow_resist", st.get("slowr", 0) * 100)
    put("crit_chance", st.get("crit", 0) * 100)
    put("crit_damage", st.get("critdmg", 0) * 100)
    put("grievous_on_hit", st.get("grievous", 0) * 100)
    for key, name, mul in (("mana", "Mana", 100), ("hpr", "HpRegen", 100), ("mpr", "ManaRegen", 100), ("mr", "MagicResist", 100),
                           ("eva", "AutoEvasion", 100), ("block", "DamageBlock", 100), ("blockch", "BlockChance", 100),
                           ("bash", "BashChance", 100), ("bashms", "BashMs", 1), ("bashdmg", "BashDamage", 100), ("mbreak", "ManaBreak", 100),
                           ("truestrike", "TrueStrike", 1), ("healamp", "HealAmp", 100), ("cdr", "Haste", 0), ("chain", "ChainDamage", 100),
                           ("dhit", "DoubleHit", 100)):
        v = st.get(key, 0)
        if not v: continue
        if key == "cdr": v, mul = 10000 / (100 - v) - 100, 100  # % shorter cooldowns → haste points
        more.append((name, round(v * mul)))
    return f, more


def core_version(st):
    """Core: only core stats (attributes, mana, evasion … turned into core ones)."""
    a = st.get("all", 0)
    s, g, i = st.get("str", 0) + a, st.get("agi", 0) + a, st.get("int", 0) + a
    f, more = {}, []
    put = lambda k, v: v and f.__setitem__(k, f.get(k, 0) + round(v))
    put("health", st.get("hp", 0) * 100 + s * 2000)
    put("attack", st.get("dmg", 0) * 100 + st.get("crit", 0) * 50 + st.get("bash", 0) * 50 + st.get("mbreak", 0) * 10 + st.get("chain", 0) * 10
        + st.get("ls", 0) * 40)
    put("attack_speed", st.get("as", 0) * 70 + g * 100 + st.get("dhit", 0) * 10)
    put("defence", st.get("armor", 0) * 500 + g * 85 + st.get("eva", 0) * 60 + st.get("block", 0) * 30)
    put("elemental_defence", st.get("mr", 0) * 120)
    put("elemental_power", i * 100 + st.get("sls", 0) * 50)
    put("elemental_haste", st.get("mana", 0) * 4 + st.get("mpr", 0) * 400)
    put("move_speed", st.get("ms", 0) * 60)
    put("move_speed_pct", st.get("mspct", 0) * 100)
    put("skill_amp", st.get("amp", 0) * 100)
    put("skill_range", st.get("range", 0) * 100)
    put("skill_radius", st.get("aoe", 0) * 100)
    put("tenacity", st.get("sr", 0) * 100)
    put("slow_resist", st.get("slowr", 0) * 100)
    if st.get("cdr"):
        h = round((10000 / (100 - st["cdr"]) - 100) * 100)
        put("elemental_haste", h), put("non_elemental_haste", h)
    regen = st.get("hpr", 0) * 100 + s * 10 + st.get("healamp", 0) * 10
    if regen: more.append(("HpRegen", round(regen)))
    return f, more


FIELDS = ["name", "cost", "health", "attack", "elemental_power", "defence", "elemental_defence", "attack_speed", "move_speed", "elemental_haste",
          "non_elemental_haste", "skill_range", "skill_radius", "tenacity", "active", "active_cd_ms", "slow_resist", "move_speed_pct", "limit",
          "group", "from", "lifesteal", "grievous_on_hit", "crit_chance", "crit_damage", "skill_amp", "spellvamp", "more", "feature", "scepter",
          "true_sight", "consumed", "aura", "mech", "section", "replaced_in", "info", "use_ms", "use_heal", "use_mana", "icon", "secret", "charges",
          "drop", "skill", "passive", "pv", "pv2", "pms", "prange"]
ACTIVE = {"skill": "Skill", "tp": "Teleport", "tree": "EatTree", "cut": "CutTree", "refresh": "Refresh", "midas": "Midas", "bottle": "Bottle",
          "wand": "Wand", "toggle": "Toggle", "consume": "Consume", "drink": "Drink", "smoke": "Smoke", "reflect": "Reflect",
          "immune": "SpellImmunity", "shadow": "Shadow", "ward": "Ward", "sentry": "SentryWard", "reveal": "Reveal"}
CORE_OK = {"skill", "tree", "cut", "drink", "wand"}  # actives that are core mechanics (the rest: Dota-like version only)
DOTA_ONLY_SKILLS = {"Hexing Bolt", "Blood Feast", "Ether Blast", "Discord Veil", "Blood Pact"}  # statuses / stats of the Dota-like section


def num(v):
    v = int(v)
    return f"{v:,}".replace(",", "'") if abs(v) >= 1000 else str(v)


def cpp_str(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'


def item_cpp(vals):
    out = []
    for k in FIELDS:
        if k not in vals: continue
        v = vals[k]
        if k in ("name", "icon", "skill", "info"): out.append(f".{k} = {cpp_str(v)}")
        elif k == "from": out.append(".from = {" + ", ".join(cpp_str(p) for p in v) + "}")
        elif k == "more": out.append(".more = {{" + ", ".join(f"{{StatKey::{n}, {num(x)}}}" for n, x in v) + "}}")
        elif k in ("active", "limit", "group", "passive", "feature", "mech", "section", "replaced_in"): out.append(f".{k} = {v}")
        elif isinstance(v, bool): out.append(f".{k} = {'true' if v else 'false'}")
        else: out.append(f".{k} = {num(v)}")
    return "ItemDef{" + ", ".join(out) + "}"


def price(c):
    return int(round(c * PRICE / 5)) * 5


def build_row(r, dota, names):
    x = r["x"]
    f, more = dota_version(r["stats"]) if dota else core_version(r["stats"])
    vals = {"name": r["en"] + (D if dota else ""), "cost": price(r["cost"])}
    vals.update(f)
    if dota and "toggle" in x:  # the switched stats: one `more` row per state (they come first)
        tf, tm = dota_version(parse(x["toggle"]))
        more = tm + more
    if len(more) > 8: more = more[:8]
    act = x.get("act")
    if not dota:
        act = x.get("core_act", act)
        if act and (act[0] not in CORE_OK or (act[0] == "skill" and act[1] in DOTA_ONLY_SKILLS)): act = None
        if act and act[0] == "drink" and act[1] < 0: act = None  # (paying with health for mana: the Dota-like rule)
    if act and not dota and act[0] == "drink":
        # [U-657] the core version drinks with the shared data active ItemActive::Use (economy.cpp: on me, not stopped by damage);
        # the Dota-like Drink (on an ally too, stopped by a champion's hit, paid with health) stays in the section version
        hp, mana, ms = act[1], act[2], act[3]
        vals["active"] = "ItemActive::Use"
        if "cd" in x: vals["active_cd_ms"] = x["cd"] * 1000
        gives = " and ".join(([f"heals {hp}"] if hp else []) + ([f"+{mana} mana"] if mana else []))
        vals["info"] = f"Use: {gives}" + (f" over {ms / 1000:g} s." if ms else " at once.")
        if ms: vals["use_ms"] = ms
        if hp: vals["use_heal"] = hp * 100
        if mana: vals["use_mana"] = mana * 100
    elif act:
        vals["active"] = "ItemActive::" + ACTIVE[act[0]]
        if "cd" in x: vals["active_cd_ms"] = x["cd"] * 1000
        k = act[0]
        if k == "skill": vals["skill"] = act[1]
        elif k in ("tp",): vals["pv"], vals["pms"] = act[1], act[2]
        elif k == "tree": vals["pv"], vals["pms"] = act[1], act[2]
        elif k == "cut": vals["prange"] = act[1]
        elif k == "midas": vals["pv"], vals["pv2"] = act[1], act[2]
        elif k in ("bottle", "drink"): vals["pv"], vals["pv2"], vals["pms"] = act[1], act[2], act[3]
        elif k == "wand": vals["pv"], vals["pv2"] = act[1], act[2]
        elif k == "toggle": vals["pv"], vals["pv2"] = act[1], act[2]
        elif k == "consume": vals["pv"] = act[1]
        elif k == "smoke": vals["prange"], vals["pms"] = act[1], act[2]
        elif k == "reflect": vals["pms"] = act[2]
        if k in ("immune",): vals["mech"] = "kItemMechSpellImmunity"
        if k in ("ward", "sentry", "reveal"): vals["mech"] = "kItemMechWards"
        if k == "shadow": vals["feature"] = "kFeatInvisBit"
    if r["parts"]:
        parts = []
        for p in r["parts"]:
            p = p.rstrip("?")
            row = names.get(p)
            if not row or (not dota and row["x"].get("core", True) is False): continue
            parts.append(row)
        parts.sort(key=lambda q: -q["cost"])
        vals["from"] = [q["en"] + (D if dota else "") for q in parts[:3]]
    if x.get("boots"): vals["limit"], vals["group"] = "BuyLimit::OnePerGroup", "ItemGroup::Boots"
    elif x.get("one") or act and act[0] in ("skill", "immune", "refresh", "midas", "shadow", "toggle", "reflect") and r["cost"] >= 1500:
        vals["limit"] = "BuyLimit::One"
    if dota:
        if more: vals["more"] = more
        if x.get("scepter"): vals["scepter"], vals["feature"] = True, "kFeatScepterBit"
        if x.get("tsight"): vals["true_sight"], vals["feature"] = x["tsight"], "kFeatInvisBit"
        if x.get("cons"): vals["consumed"] = True
        if x.get("aura"): vals["aura"] = x["aura"]
        vals["section"] = "kItemSecDota"
        if x.get("core", True): vals["icon"] = r["en"]
        if x.get("sec"): vals["secret"] = True
        if x.get("ch"): vals["charges"] = x["ch"]
        if x.get("drop"): vals["drop"] = x["drop"]
        if "pas" in x:
            p = x["pas"] + (0, 0, 0, 0)
            vals["passive"] = "ItemPassive::" + p[0]
            if p[0] in ("ArmorCut", "EnemyArmorAura"): p = (p[0], p[1] * 5) + p[2:]  # Dota armour → defence (× 5)
            for key, v in zip(("pv", "pv2", "pms", "prange"), p[1:5]):
                if v: vals[key] = vals.get(key, 0) or v
    else:
        if more: vals["more"] = more
        if x.get("scepter"): vals["scepter"], vals["feature"] = True, "kFeatScepterBit"
        if x.get("cons") and act: vals["consumed"] = True
        if x.get("ch") and act: vals["charges"] = x["ch"]
        vals["replaced_in"] = "kItemSecDota"
    return vals


def neutral_cpp(r):
    f, more = dota_version(r["stats"])
    vals = {"name": r["en"]}
    vals.update(f)
    if more: vals["more"] = more[:8]
    if "pas" in r["x"]:
        p = r["x"]["pas"] + (0, 0, 0, 0)
        vals["passive"] = "ItemPassive::" + p[0]
        if p[0] in ("ArmorCut", "EnemyArmorAura"): p = (p[0], p[1] * 5) + p[2:]
        for key, v in zip(("pv", "pv2", "pms", "prange"), p[1:5]):
            if v: vals[key] = v
    return vals


def main():
    names = {r["orig"]: r for r in ROWS}
    assert len(names) == len(ROWS), "two rows of one item"
    out, lang = [], []
    for dota in (False, True):
        for r in ROWS:
            if not dota and r["x"].get("core", True) is False: continue
            out.append(build_row(r, dota, names))
    # costs: a recipe never below 0 (a whole item costs at least its parts)
    by = {v["name"]: v for v in out}
    changed = True
    while changed:
        changed = False
        for v in out:
            parts = sum(by[p]["cost"] for p in v.get("from", []))
            if parts > v["cost"]:
                v["cost"], changed = parts, True
    neutral = [(neutral_cpp(r), r["tier"]) for r in NEUTRAL]
    for r in ROWS:
        if r["x"].get("core", True) is not False: lang.append((r["en"], r["pl"]))
        lang.append((r["en"] + D, r["pl"] + D))
    for r, (v, _) in zip(NEUTRAL, neutral):
        lang.append((v["name"], r["pl"]))
    allnames = [v["name"] for v in out] + [v["name"] for v, _ in neutral]
    assert len(set(allnames)) == len(allnames), "a name used twice"
    builtin = set(re.findall(r'\.name = "([^"]+)"', (ROOT / "src/core/items.hpp").read_text()))
    assert not builtin & set(allnames), f"names of built-in items: {builtin & set(allnames)}"
    orig = {r["orig"] for r in ROWS} | {r["orig"] for r in NEUTRAL}
    assert not orig & set(allnames), f"original names used: {orig & set(allnames)}"
    hpp = ['#pragma once',
           '// [U-656] worker items-dota: the Dota 2 shop and neutral items as our own items (names, words and numbers ours; the mechanics',
           '// follow the originals). GENERATED by tools/items/dota_items.py — change the rows there and run it again.',
           '// Each shop item twice: the core version (core stats; not sold where the Dota-like section is on) and "<name> (Dota)" (Dota\'s',
           '// stats, actives, passives, secret shop, charges, drops; sold only there). Included by core/items.hpp (needs ItemDef, NeutralItem).',
           'namespace em {', '', 'inline constexpr std::array kItemsDota = {']
    hpp += [f"    {item_cpp(v)}," for v in out]
    hpp += ['};', '', '// [U-657] Dota-like neutral items: tier 1 … 5 (dota.cpp: from 5, 15, 25, 35, 60 min), dropped on the ground by jungle monsters',
            'inline constexpr std::array kNeutralItemsDota = {']
    hpp += [f"    NeutralItem{{{item_cpp(v)}, {t}}}," for v, t in neutral]
    hpp += ['};', '', '}  // namespace em', '']
    (ROOT / "src/core/items_dota.hpp").write_text("\n".join(hpp))
    # Polish names (only the missing lines are added)
    pl = ROOT / "lang/pl.txt"
    have = {ln.split("=", 1)[0] for ln in pl.read_text().splitlines() if "=" in ln}
    add = [f"{en}={p}" for en, p in lang if en not in have]
    if add: pl.write_text(pl.read_text().rstrip("\n") + "\n" + "\n".join(add) + "\n")
    print(f"{len(out)} shop items ({sum(1 for v in out if 'replaced_in' in v)} core, {sum(1 for v in out if 'section' in v)} Dota-like), "
          f"{len(neutral)} neutral items, {len(add)} Polish lines added")
    icons(out, neutral)


# ---------------------------------------------------------------- icons: a stat-icon style picture (ComfyUI is not running)
CAT_COL = {"consumable": (70, 150, 90), "attribute": (150, 120, 70), "equipment": (150, 80, 60), "misc": (90, 110, 150), "secret": (130, 80, 160),
           "accessory": (60, 130, 140), "support": (80, 150, 120), "magical": (90, 90, 170), "armor": (110, 110, 120), "weapon": (160, 70, 60),
           "armament": (170, 120, 60), "neutral": (90, 140, 70)}
STAT_ICON = {"str": "strength", "agi": "agility", "int": "intelligence", "all": "buff_power", "dmg": "attack", "as": "attack_speed", "armor": "defence",
             "hp": "health", "mana": "mana", "hpr": "hp_regen", "mpr": "mana_regen", "ms": "move_speed", "mspct": "move_speed_pct",
             "mr": "magic_resist", "eva": "auto_evasion", "ls": "lifesteal", "sls": "spellvamp", "amp": "skill_amp", "range": "skill_range",
             "aoe": "skill_radius", "sr": "tenacity", "slowr": "slow_resist", "crit": "crit_chance", "critdmg": "crit_damage", "block": "damage_block",
             "blockch": "block_chance", "bash": "bash_chance", "bashms": "bash_ms", "bashdmg": "bash_damage", "mbreak": "mana_break",
             "truestrike": "true_strike", "healamp": "heal_amp", "cdr": "haste", "chain": "chain_damage", "dhit": "double_hit", "grievous": "grievous_on_hit"}
ACT_ICON = {"tp": "move_speed", "smoke": "quiet", "ward": "true_sight", "sentry": "true_sight", "reveal": "true_sight", "tree": "hp_regen",
            "cut": "wall_damage", "refresh": "haste", "midas": "gold", "bottle": "healing", "wand": "healing", "drink": "healing", "consume": "experience",
            "immune": "magic_resist", "shadow": "untouchable", "reflect": "damage_taken", "skill": "cast_speed", "toggle": "strength"}


def icons(out, neutral):
    try:
        from PIL import Image, ImageDraw, ImageFilter
    except ImportError:
        print("no PIL: icons skipped")
        return
    stats_dir = ROOT / "resourcepacks/default/icons/stats"
    dst = ROOT / "resourcepacks/default/icons/items"
    made = 0
    jobs = [(r["en"], r) for r in ROWS if r["x"].get("core", True) is not False]
    jobs += [(r["en"] + D, r) for r in ROWS if r["x"].get("core", True) is False]
    jobs += [(v["name"], dict(r, cat="neutral")) for r, (v, _) in zip(NEUTRAL, neutral)]
    for name, r in jobs:
        slug = "".join("_" if ch in " -" else ch.lower() for ch in name if ch != "'")
        path = dst / f"{slug}.png"
        if path.exists(): continue
        keys = sorted(r["stats"], key=lambda k: -abs(r["stats"][k]) * (3 if k in ("dmg", "str", "agi", "int", "all") else 1))
        icons_ = [STAT_ICON[k] for k in keys if k in STAT_ICON]
        act = r["x"].get("act")
        if act: icons_.insert(0, ACT_ICON.get(act[0], "cast_speed"))
        if "pas" in r["x"]: icons_.insert(1 if act else 0, {"Cleave": "skill_width", "ArmorCut": "elemental_penetration", "SlowOnHit": "slow_resist",
                                                            "BurnAura": "damage_over_time", "ProcDamage": "on_hit_damage", "SpellBlock": "shield",
                                                            "DamageReturn": "damage_taken", "MaxHpRegen": "hp_regen", "EnemyArmorAura": "elemental_penetration",
                                                            "MinionDamage": "minions", "WandCharges": "healing", "KillCharges": "experience",
                                                            "BarrierCharges": "shield", "AutoShield": "untouchable", "ExtraShots": "attack_range",
                                                            "PoisonMaxHp": "on_hit_max_hp", "RegenCutAura": "regen_cut_on_hit"}.get(r["x"]["pas"][0], "buff_power"))
        if not icons_: icons_ = ["buff_power"]
        S = 96
        col = CAT_COL.get(r["cat"], (100, 100, 100))
        img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
        d = ImageDraw.Draw(img)
        for k in range(24):  # a soft round gradient in the category's colour
            t = k / 23
            c2 = tuple(int(v * (0.35 + 0.65 * t)) for v in col) + (255,)
            m = int(2 + t * 30)
            d.rounded_rectangle([m, m, S - 1 - m, S - 1 - m], radius=max(4, 18 - m // 2), fill=c2)
        seed = sum(ord(ch) for ch in name)
        for k in range(5):  # a few faint rings so items of one stat look apart
            rr = 12 + (seed * (k + 3)) % 30
            cx, cy = (seed * (k + 7)) % S, (seed * (k + 11)) % S
            d.ellipse([cx - rr, cy - rr, cx + rr, cy + rr], outline=tuple(min(255, v + 40) for v in col) + (60,), width=2)
        def paste(icon, size, x, y, alpha=1.0):
            p = stats_dir / f"{icon}.png"
            if not p.exists(): p = stats_dir / "buff_power.png"
            ic = Image.open(p).convert("RGBA").resize((size, size), Image.LANCZOS)
            if alpha < 1: ic.putalpha(ic.getchannel("A").point(lambda a: int(a * alpha)))
            shadow = Image.new("RGBA", ic.size, (0, 0, 0, 0))
            shadow.putalpha(ic.getchannel("A").point(lambda a: int(a * 0.6)))
            img.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(2)), (x + 2, y + 3))
            img.alpha_composite(ic, (x, y))
        paste(icons_[0], 64, 16, 14)
        if len(icons_) > 1:
            d.ellipse([56, 56, 92, 92], fill=(20, 18, 24, 220))
            paste(icons_[1], 30, 59, 59)
        if r["x"].get("sec"): d.polygon([(6, 6), (22, 6), (6, 22)], fill=(200, 150, 255, 255))  # a secret shop item: a violet corner
        img.save(path)
        made += 1
    print(f"{made} icons made")


if __name__ == "__main__":
    main()
