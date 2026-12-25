"""Effects of Megazillo (192 x 64), ported from its own firmware, registered in
the zilloscope registry. Each effect has its own files (<type>.cpp,
<type>.h) and registration function (megazillo::register_<type>): the device compiles only the effects its YAML names,
the simulator all of them (its test bench)."""
import esphome.config_validation as cv
from esphome.components.zilloscope import registry

CODEOWNERS = []
DEPENDENCIES = ["zilloscope"]

_SIZE = registry.exactly(192, 64)
_effect = registry.effects_of("megazillo", _SIZE, __name__)


def _tour(*places):
    """An effect that takes several places in turn: "tour" (the default: all of them), or the one to stay in (tour.h)."""
    return cv.one_of("tour", *places, lower=True)


FILTER_SOURCE_FILES = registry.source_filter(__name__)

# fire: Liemmerle's fire effect algorithm (fire.h).
# block: the fire's cell size in pixels, 2 by default (1 fine, 4 coarse).
# speed: pace of the whole scene, 1 = as designed; the fire's at most 2, as its steps cost each time (twice as many
# per frame at 2).
_effect("fire", cv.Schema({
    cv.Optional("block"): cv.one_of(1, 2, 4, int=True),
    cv.Optional("speed"): cv.float_range(0.25, 2),
}))
for _name in ("bubbles", "trees", "aliens", "aurora"):
    _effect(_name, cv.Schema({cv.Optional("speed"): registry.SPEED}))
# snow: speed, pace of the whole scene, 1 = as designed.
_effect("snow", cv.Schema({cv.Optional("speed"): registry.SPEED}))
# crystals: six-armed snow crystals spinning as they fall. speed: pace of the whole scene, 1 = as designed.
_effect("crystals", cv.Schema({cv.Optional("speed"): registry.SPEED}))
# matrix: style megazillo (Megazillo's glyph rain, the default) or origin (the Zillominee's original effect, scaled to
# 64 rows). speed: pace of the whole scene, 1 = as designed.
_effect("matrix", cv.Schema({
    cv.Optional("style"): cv.one_of("megazillo", "origin", lower=True),
    cv.Optional("speed"): registry.SPEED,
}))
# warp: hud (the HUD, on by default), tunnel (rings rushing past during the jump), colors (rainbow streaks during the
# jump); they combine freely. ludicrous: another jump, through light speed, ridiculous speed and ludicrous speed until
# the stars weave a tartan, then the brakes: tour (another tartan at each jump) or the one to keep; without it, the
# usual jump. Its tunnel and its colours are the tartan's: neither tunnel: true nor colors: true with it. hud is then
# the names of the speeds, the warp factor and its gauge. speed: pace of the whole scene, 1 = as designed.
def _ludicrous_alone(options):
    others = [other for other in ("tunnel", "colors") if options.get(other)]
    if "ludicrous" in options and others:
        raise cv.Invalid(f"warp: {' and '.join(others)} cannot go with ludicrous, whose jump has a tunnel and colours "
                         f"of its own (the tartan's): remove {'them' if len(others) > 1 else 'it'}, or remove ludicrous")
    return options


_effect("warp", cv.Schema({
    cv.Optional("hud"): cv.boolean,
    cv.Optional("tunnel"): cv.boolean,
    cv.Optional("colors"): cv.boolean,
    cv.Optional("ludicrous"): _tour("red", "green", "blue", "gold"),
    cv.Optional("speed"): registry.SPEED,
}).add_extra(_ludicrous_alone), sources=["warp_stars.h", "warp_ludicrous.cpp", "warp_ludicrous.h",
                                         "warp_ludicrous_art.h"])
# sunset: cycle (the sun sets and rises over 90 s), background (mountains or city), foreground (grid or sea); they
# combine freely. speed: pace of the whole scene, 1 = as designed.
_effect("sunset", cv.Schema({
    cv.Optional("cycle"): cv.boolean,
    cv.Optional("background"): cv.one_of("mountains", "city", lower=True),
    cv.Optional("foreground"): cv.one_of("grid", "sea", lower=True),
    cv.Optional("speed"): registry.SPEED,
}))
# plasma: style megazillo (Megazillo's own, the default), lava (a lava lamp in a wide tank) or neon (the contour lines
# of a plasma field). speed: pace of the whole scene, 1 = as designed.
_effect("plasma", cv.Schema({
    cv.Optional("style"): cv.one_of("megazillo", "lava", "neon", lower=True),
    cv.Optional("speed"): registry.SPEED,
}))

# aquarium: the Zillominee's panorama of a reef and an abyss, scrolling. depth (a near plane in parallax, soft light
# shafts, tails beating), inhabitants (a wreck, an anglerfish, garden eels, sponges, urchins), life (a second
# clownfish, a silver shoal, a sea turtle); they combine freely. speed: pace of the whole scene, 1 = as designed.
_effect("aquarium", cv.Schema({
    cv.Optional("depth"): cv.boolean,
    cv.Optional("inhabitants"): cv.boolean,
    cv.Optional("life"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}))

# marbles: glass marbles that roll with the display's tilt and jump at a tap on the frame (the motion capability,
# required: without it, the unavailable screen). count: how many, 34 by default.
_effect("marbles", cv.Schema({cv.Optional("count"): cv.int_range(4, 80)}), extensions={"motion": registry.REQUIRED})

# bricks: a brick breaker that plays by itself, a new wall every 45 s. style: classic (a paddle at the bottom, the
# default), duel (two paddles at the sides, the wall between them) or pictures (the wall is a picture in small bricks).
# speed: pace of the whole scene, 1 = as designed.
_effect("bricks", cv.Schema({
    cv.Optional("style"): cv.one_of("classic", "duel", "pictures", lower=True),
    cv.Optional("speed"): registry.SPEED,
}))

# life: Conway's Game of Life, a new board every 22 s. style: colonies (five colours that meet and take land from each
# other, the default), mandala (a kaleidoscope: seeds with two mirrors) or machines (glider guns, ZILLO dissolving,
# spaceships and pulsars, in turn). speed: pace of the whole scene, 1 = as designed; at most 2, as its steps cost each
# time (twice as many per frame at 2).
_effect("life", cv.Schema({
    cv.Optional("style"): cv.one_of("colonies", "mandala", "machines", lower=True),
    cv.Optional("speed"): cv.float_range(0.25, 2),
}))

# plumber: a platform game that plays by itself, a new level every 48 s, four worlds in turn (day, cave, forest,
# castle). world: tour (the four in turn, the default) or the one to stay in. hud (the coins and the time, on by
# default). speed: pace of the whole scene, 1 = as designed.
_effect("plumber", cv.Schema({
    cv.Optional("world"): _tour("day", "cave", "forest", "castle"),
    cv.Optional("hud"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}))

# meteors: a ship in a field of rocks, that plays by itself, a new wave every 45 s. style: arcade (bare lines of light,
# the default), neon (coloured tubes over a grid that every blast bends), relief (rocks in relief, a planet behind) or
# deep (the same, the screen following the ship through a larger world, with a radar). ships: 1 (the default) or 2, each
# with its score. hud (the scores and the ships left, on by default). speed: pace of the whole scene, 1 = as designed.
_effect("meteors", cv.Schema({
    cv.Optional("style"): cv.one_of("arcade", "neon", "relief", "deep", lower=True),
    cv.Optional("ships"): cv.int_range(1, 2),
    cv.Optional("hud"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}))

# shooter: a side-scrolling shooter that plays by itself, a raid every 48 s, four worlds in turn (a belt of rocks, a hive,
# the clouds, a foundry), each with its boss. style: console (shaded sprites in painted worlds, the default) or shadows
# (the same game as dark shapes against a bright sky). world: tour (the four in turn, the default) or the one to stay
# in. hud (the score, the charge and the boss's strength, on by default). speed: pace of the whole scene, 1 = as
# designed.
_effect("shooter", cv.Schema({
    cv.Optional("style"): cv.one_of("console", "shadows", lower=True),
    cv.Optional("world"): _tour("belt", "hive", "clouds", "foundry"),
    cv.Optional("hud"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}))

# train: trains seen from outside, each in a land of its own; the camera slides along the cars and comes back. style:
# tour (each train in turn, 40 s each, the default), steam, bullet, freight, night, frontier or metro. landscape: own
# (the train's, the default), country, bay, plains, north, desert or city. light: cycle (a day in 4 minutes, the
# default), morning, day, evening or night; the city's is always the night's. weather (petals, snow, rain and storms, on
# by default). speed: pace of the whole scene, 1 = as designed.
_effect("train", cv.Schema({
    cv.Optional("style"): _tour("steam", "bullet", "freight", "night", "frontier", "metro"),
    cv.Optional("landscape"): cv.one_of("own", "country", "bay", "plains", "north", "desert", "city", lower=True),
    cv.Optional("light"): cv.one_of("cycle", "morning", "day", "evening", "night", lower=True),
    cv.Optional("weather"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}))

# bombers: four players who lay bombs in a maze, a round every 49 s that ends with one winner, four arenas in turn (a
# garden, ice, a factory, a beach). style: classic (the default) or dark (the same rounds in a dark maze, lit by the
# players' lamps, the fuses and the flames). arena: tour (the four in turn, the default) or the one to stay in. speed:
# pace of the whole scene, 1 = as designed.
_effect("bombers", cv.Schema({
    cv.Optional("style"): cv.one_of("classic", "dark", lower=True),
    cv.Optional("arena"): _tour("garden", "ice", "factory", "beach"),
    cv.Optional("speed"): registry.SPEED,
}))

# screensavers: the screen savers of the nineties, a chapter each. style: tour (in turn, the default) or the one to stay in.
# pipes, flying, lines, logo, maze, skyline: false leaves that one out of the tour (not all of them). shuffle: a new order
# each round (the default), or the order above. duration: the seconds of a chapter, 45 by default. tube: the picture of an
# old tube shuts and opens again between two chapters (on by default), or a plain cut. speed: pace of the whole scene, 1 =
# as designed.
_SAVERS = ("pipes", "flying", "lines", "logo", "maze", "skyline")


def _a_saver_left(options):
    if options.get("style", "tour") == "tour" and not any(options.get(saver, True) for saver in _SAVERS):
        raise cv.Invalid(f"screensavers: every saver is left out of the tour ({', '.join(_SAVERS)}): keep one of them")
    return options


_effect("screensavers", cv.Schema({
    cv.Optional("style"): _tour(*_SAVERS),
    **{cv.Optional(saver): cv.boolean for saver in _SAVERS},
    cv.Optional("shuffle"): cv.boolean,
    cv.Optional("duration"): cv.int_range(20, 55),
    cv.Optional("tube"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}).add_extra(_a_saver_left), sources=["screensaver.h"] + [
    f"screensavers_{saver}{end}" for saver in _SAVERS for end in (".cpp", ".h")])

# marble_run: a machine that marbles go through, one every 1.3 s: a lift, a loop, a see-saw, then a zigzag and bars that
# ring, or a jump and a big wheel or a bowl. style: workshop (the whole machine, in wood and steel, the default) or
# close_up (twice as large, a toy in the open air: the display follows a marble, then another). neon (lines of light in
# the dark, a trail behind each marble, in both styles; off by default). speed: pace of the whole scene, 1 = as designed.
_effect("marble_run", cv.Schema({
    cv.Optional("style"): cv.one_of("workshop", "close_up", lower=True),
    cv.Optional("neon"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}))

# fireworks: fireworks over a town and the river that mirrors them, another show every 45 s: shells one by one, in pairs,
# over fountains, a volley, golden willows. new_year (a countdown and wishes made of sparks open each show, the clock of
# the tower reaches midnight; off by default), close_up (no town, shells almost twice as large; off by default); they
# combine freely. speed: pace of the whole scene, 1 = as designed.
_effect("fireworks", cv.Schema({
    cv.Optional("new_year"): cv.boolean,
    cv.Optional("close_up"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}))

# racer: a road race seen from behind, that plays by itself, a new stage every 45 s: bends, hills, traffic to overtake.
# vehicle: car (an open car, the default), motorbike (it leans in the bends) or formula (the grand prix: the lights,
# seven cars to overtake, the finish). style: tour (the four places in turn, with a tunnel between two of them, the
# default) or the one to stay in; no effect with formula, which has a circuit of its own. hud (the time or the position,
# the speed, the name of the stage, on by default). speed: pace of the whole scene, 1 = as designed.
_effect("racer", cv.Schema({
    cv.Optional("vehicle"): cv.one_of("car", "motorbike", "formula", lower=True),
    cv.Optional("style"): _tour("coast", "desert", "city", "alps"),
    cv.Optional("hud"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}))

# gold_runner: a runner who takes all the gold of a level by himself: ladders, bars, bricks to dig, guards who fall in
# the holes, then a ladder leads out. style: modern (a painted world for each level, the default) or retro (flat colours
# on black, a line of score). close_up: twice as large, the picture goes with the runner (off by default: the whole
# level). world: tour (all in turn, the default) or the one to stay in. hud, on by default: false removes the gold
# counter and the small name of the level, or the line of score of retro; the large words of modern, at the start and at
# the end of a level, stay. speed: pace of the whole scene, 1 = as designed.
_effect("gold_runner", cv.Schema({
    cv.Optional("style"): cv.one_of("modern", "retro", lower=True),
    cv.Optional("close_up"): cv.boolean,
    cv.Optional("world"): _tour("mine", "temple", "ice", "castle"),
    cv.Optional("hud"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}), sources=["gold_runner_game.cpp", "gold_runner_game.h", "gold_runner_art.h", "gold_runner_levels.h"])

# lightbikes: four riders on machines of light who play by themselves, a round every 25 s; each leaves a wall, and the
# last one to ride wins. style: above (the whole arena from above, the default), arena (in perspective, from the stands)
# or behind (the camera rides behind one of the four, takes another when they lose, and goes round the winner). speed:
# pace of the whole scene, 1 = as designed.
_effect("lightbikes", cv.Schema({
    cv.Optional("style"): cv.one_of("above", "arena", "behind", lower=True),
    cv.Optional("speed"): registry.SPEED,
}), sources=["lightbikes_round.cpp", "lightbikes_round.h", "lightbikes_art.h", "lightbikes_draws.h"])

# speedster: a hare who runs very fast, another run every 45 s, in four zones in turn: hills, loops, springs, machines
# to bounce on, rings to take, then the gate. style: run (a large hare, the camera goes round the loops with it, the
# default), course (a small one, whole loops on the display) or pipe (seen from behind in a pipe, rings to take and
# bombs to avoid). zone: tour (the four in turn, the default) or the one to stay in. hud (the rings and the time), on by
# default: false removes them, the title cards stay. speed: pace of the whole scene, 1 = as designed.
_effect("speedster", cv.Schema({
    cv.Optional("style"): cv.one_of("run", "course", "pipe", lower=True),
    cv.Optional("zone"): _tour("meadow", "canyon", "neon", "glacier"),
    cv.Optional("hud"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}), sources=["speedster_run.cpp", "speedster_run.h", "speedster_pipe.cpp", "speedster_pipe.h", "speedster_art.h"])

# blocks: two animals who play falling blocks against each other by themselves, a game every 44 s: the lines that one
# clears go to the other as grey lines from below. blocks: the look of the blocks, random (another one each game, the
# default), gems, neon, candy or wood. scene: the scenery, random (another one each game, the default) or one of the same
# four; the two are drawn apart. speed: pace of the whole scene, 1 = as designed.
_BLOCKS = ("random", "gems", "neon", "candy", "wood")
_effect("blocks", cv.Schema({
    cv.Optional("blocks"): cv.one_of(*_BLOCKS, lower=True),
    cv.Optional("scene"): cv.one_of(*_BLOCKS, lower=True),
    cv.Optional("speed"): registry.SPEED,
}), sources=["blocks_game.cpp", "blocks_game.h", "blocks_scenery.cpp", "blocks_scenery.h", "blocks_art.h",
             "blocks_draws.h"])

# demons: a soldier alone against demons, seen through his eyes, who plays by himself, another map every 45 s, in four
# places in turn: rooms of all heights, courtyards under the sky, pools, three weapons, a horned lord, then the gate.
# place: tour (the four in turn, the default) or the one to stay in. hud (the bar under the view: shells, life, his
# face, armour, demons killed), on by default: false gives the whole height to the view, with the weapon alone; the name
# of the place and the score at the end stay. speed: pace of the whole scene, 1 = as designed.
_effect("demons", cv.Schema({
    cv.Optional("place"): _tour("base", "citadel", "foundry", "inferno"),
    cv.Optional("hud"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}), sources=["demons_level.cpp", "demons_level.h", "demons_game.cpp", "demons_game.h", "demons_stones.cpp",
             "demons_stones.h", "demons_view.cpp", "demons_view.h", "demons_art.h", "demons_draws.h"])

# tiny_racers: four tiny racers at home and around it, seen from above, who play by themselves, a race every 45 s: cars,
# boats and planes. The picture follows the first one; whoever is left behind is out; three points win. place: tour (all
# of them in turn, the default), breakfast, desk, workbench, billiards, bath, pond, bedroom or garden. hud (the points
# of the four, on by default). speed: pace of the whole scene, 1 = as designed.
_effect("tiny_racers", cv.Schema({
    cv.Optional("place"): _tour("breakfast", "desk", "workbench", "billiards", "bath", "pond", "bedroom", "garden"),
    cv.Optional("hud"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}), sources=["tiny_racers_race.cpp", "tiny_racers_race.h", "tiny_racers_places.cpp", "tiny_racers_places.h",
             "tiny_racers_art.h", "tiny_racers_draws.h"])

# muncher: a hungry hero who eats every crumb of a maze, hunted by four pursuers; four large crumbs turn the hunt round
# for a while. It plays by itself, a level every 55 s. style: modern (default: hedges, coral, stone, tubes of light) or
# retro (thin lines on black, flat colours; the same levels). world: tour (default: garden, reef, manor, factory in
# turn) or one of them to stay in. hud: the lives and the gauge of the crumbs, true by default. speed: pace of the whole
# scene, 1 = as designed.
_effect("muncher", cv.Schema({
    cv.Optional("style"): cv.one_of("modern", "retro", lower=True),
    cv.Optional("world"): _tour("garden", "reef", "manor", "factory"),
    cv.Optional("hud"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}), sources=["muncher_level.cpp", "muncher_level.h", "muncher_scenery.cpp", "muncher_scenery.h", "muncher_art.h",
             "muncher_draws.h"])

# artillery: two teams of three moles who shoot at each other by themselves on an island that the blasts dig, a battle
# every 55 s. close_up: twice as large, the picture goes with the mole and its shot (off by default: the whole island).
# place: tour (default: meadow, canyon, snow, moon in turn) or one of them to stay in; the moon pulls less.
# hud: the points and the wind, true by default. speed: pace of the whole scene, 1 = as designed.
_effect("artillery", cv.Schema({
    cv.Optional("close_up"): cv.boolean,
    cv.Optional("place"): _tour("meadow", "canyon", "snow", "moon"),
    cv.Optional("hud"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}), sources=["artillery_battle.cpp", "artillery_battle.h", "artillery_draws.h", "artillery_art.h"])


@registry.option_kind("choice", choices=["random", *(str(n) for n in range(1, 11))])
def _animals(value):
    """How many animals cross: a number or its text, as YAML gives both, or random; the C++ reads the text."""
    text = str(value).lower()
    if text not in _animals.zs_option["choices"]:
        raise cv.Invalid(f"animals: {value} is not random nor a whole number from 1 to 10")
    return text


# crossing: animals who cross roads, rails and rivers by themselves, a round every 30 s; whoever is bumped flies off and
# starts again. animals: how many cross, random (default: another number each round) or 1 to 10.
# place: tour (default: country, city, jungle, winter in turn) or one of them to stay in.
# hud: a dot for each animal, which takes its colour once it is home, true by default.
# speed: pace of the whole scene, 1 = as designed.
_effect("crossing", cv.Schema({
    cv.Optional("animals"): _animals,
    cv.Optional("place"): _tour("country", "city", "jungle", "winter"),
    cv.Optional("hud"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}), sources=["crossing_round.cpp", "crossing_round.h", "crossing_draws.h", "crossing_art.h"])

# dungeon: four adventurers in a dungeon, seen through their eyes, who play by themselves, another level every 45 s, in
# four places in turn: corridors with torches, gold, a door that goes up, a chest, two monsters to fight blow by blow,
# then the stairs. place: tour (the four in turn, the default) or the one to stay in. hud (the four faces and their
# life, the map that fills in, the line of text), on by default: false leaves the view, with the name of the place and
# what flies in a fight. speed: pace of the whole scene, 1 = as designed.
_effect("dungeon", cv.Schema({
    cv.Optional("place"): _tour("crypt", "sewers", "temple", "forge"),
    cv.Optional("hud"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}), sources=["dungeon_plan.cpp", "dungeon_plan.h", "dungeon_stones.cpp", "dungeon_stones.h", "dungeon_view.cpp",
             "dungeon_view.h", "dungeon_art.h"])

# storm: a storm by night, a round every 40 s: rain, neon signs, lightning that lights up the clouds. place: tour (the
# three in turn, the default), window (the city out of focus behind the glass, drops that hold it sharp and upside down),
# street (signs, umbrellas and cars, all of it again on the wet road) or sea (a lighthouse, a boat in the waves). cat:
# the cat of the window and its mug, on by default. speed: pace of the whole scene, 1 = as designed.
_effect("storm", cv.Schema({
    cv.Optional("place"): _tour("window", "street", "sea"),
    cv.Optional("cat"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}), sources=["storm_place.h", "storm_weather.cpp", "storm_weather.h", "storm_city.cpp", "storm_city.h",
             "storm_window.cpp", "storm_window.h", "storm_street.cpp", "storm_street.h", "storm_sea.cpp", "storm_sea.h",
             "storm_art.h"])


# vu_meter: what the microphone hears, on the front of an old machine; the microphone is required. style: dials (two
# needles, the level and its peak, and a red lamp when it is loud, the default) or cassette (a deck: two bars of light,
# the last seconds, a counter, a tape drawn at the start, which stops when the room is quiet). finish, of the dials
# only: random (drawn at the start, the default), cream, blue, green or night. speed: pace of the whole scene, 1 = as
# designed.
def _finish_of_the_dials(options):
    if options.get("style") == "cassette" and "finish" in options:
        raise cv.Invalid("vu_meter: finish is that of the dials, the cassette deck has none (its tape is drawn at the "
                         "start): remove finish, or style: cassette")
    return options


_effect("vu_meter", cv.Schema({
    cv.Optional("style"): cv.one_of("dials", "cassette", lower=True),
    cv.Optional("finish"): cv.one_of("random", "cream", "blue", "green", "night", lower=True),
    cv.Optional("speed"): registry.SPEED,
}).add_extra(_finish_of_the_dials), extensions={"mic": registry.REQUIRED},
        sources=["vu_meter_dials.cpp", "vu_meter_dials.h", "vu_meter_deck.cpp", "vu_meter_deck.h", "vu_meter_art.h"])

# demo: what computers showed off with, a chapter of 10 s each. style: home (the home computer, the default: copper
# bars and their logo, words that wave, a texture that turns and zooms, solids, a ball that bounces, beads, a twister,
# circles) or pc (a tunnel, a flight over a land, a knot of metal, a plate under two lamps, a cloud of dots). chapter:
# tour (those of the style in turn, the default) or the one to stay in, of that style. text: the words of copper and
# scroller, a greeting by default: at most 255 signs; capitals (small letters become capitals), digits and
# . , : ! ? - ' * (a star) < (a heart) @ (a face), a blank for any other sign, an accented letter too. A chapter has the
# time for about 40 of them, and goes on with the next ones when it comes back. speed: pace of the whole scene, 1 = as
# designed.
_DEMO_CHAPTERS = {
    "home": ("copper", "scroller", "rotozoom", "solids", "ball", "beads", "twister", "circles"),
    "pc": ("tunnel", "land", "knot", "bump", "dots"),
}


@registry.option_kind("text", hint="capitals, digits, . , : ! ? - ' * < @, 255 at most")
def _demo_words(value):
    value = cv.string(value)
    if len(value) > 255:
        raise cv.Invalid(f"text: {len(value)} signs, 255 at most")
    return value


def _chapter_of_its_style(options):
    style, chapter = options.get("style", "home"), options.get("chapter", "tour")
    if chapter != "tour" and chapter not in _DEMO_CHAPTERS[style]:
        other = next(name for name, chapters in _DEMO_CHAPTERS.items() if chapter in chapters)
        raise cv.Invalid(f"demo: {chapter} is not a chapter of the style {style} (tour, "
                         f"{', '.join(_DEMO_CHAPTERS[style])}): take one of them, or style: {other}")
    return options


_effect("demo", cv.Schema({
    cv.Optional("style"): cv.one_of(*_DEMO_CHAPTERS, lower=True),
    cv.Optional("chapter"): _tour(*_DEMO_CHAPTERS["home"], *_DEMO_CHAPTERS["pc"]),
    cv.Optional("text"): _demo_words,
    cv.Optional("speed"): registry.SPEED,
}).add_extra(_chapter_of_its_style), sources=["demo_kit.cpp", "demo_kit.h", "demo_home.cpp", "demo_home.h",
                                              "demo_pc.cpp", "demo_pc.h", "demo_art.h"])

# rescue: twenty gnomes who go home through a cave on three floors, by themselves, a level every 57 s: they walk straight
# on and turn back at walls; the first who gets where the way is cut builds a bridge, digs a tunnel, a shaft or a ramp,
# or lays a bomb, and another holds the others back. Everybody gets home.
# place: tour (default: mine, garden, ice, works in turn) or one of them to stay in.
# hud: how many are home, and brackets around who works or is ahead, true by default.
# speed: pace of the whole scene, 1 = as designed.
_effect("rescue", cv.Schema({
    cv.Optional("place"): _tour("mine", "garden", "ice", "works"),
    cv.Optional("hud"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}), sources=["rescue_cave.cpp", "rescue_cave.h", "rescue_draws.h", "rescue_art.h"])

# koi: a pond seen from above, carps of seven coats over the pebbles, who come together when they are fed. style: cycling
# (a whole day in 86 s, from the mist of the dawn to the night under the lanterns, the default), day or night (always
# that hour, a round every 43 s). season: tour (the four in turn, one a round or a day, the default) or the one to stay
# in. rain (the shower of the summer) and hud (the name of the season as it begins), on by default. speed: pace of the
# whole scene, 1 = as designed.
_effect("koi", cv.Schema({
    cv.Optional("style"): cv.one_of("cycling", "day", "night", lower=True),
    cv.Optional("season"): _tour("spring", "summer", "autumn", "winter"),
    cv.Optional("rain"): cv.boolean,
    cv.Optional("hud"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}), sources=["koi_band.h", "koi_water.cpp", "koi_water.h", "koi_fish.cpp", "koi_fish.h", "koi_light.cpp", "koi_light.h", "koi_art.h"])

# orrery: the Solar System. style: journey (the default: from the whole system down to a body, its moons and three
# figures, then back, 16.5 s each) or orbit (a probe around a world that fills the bottom of the display, from sunrise
# to the lights of the cities, 14 s each). planet: tour (each in turn, the default) or the one to stay with; sun in the
# journey alone, moon in the orbit alone. hud (the marks, the names and the figures, on by default). speed: pace of the
# whole scene, 1 = as designed.
_ORRERY_PLANETS = ("mercury", "venus", "earth", "mars", "jupiter", "saturn", "uranus", "neptune", "pluto")
_ORRERY_BODIES = {"journey": ("sun", *_ORRERY_PLANETS), "orbit": (*_ORRERY_PLANETS, "moon")}


def _orrery_body(options):
    """The Sun has no low orbit, and the journey only passes by the Moon."""
    style, planet = options.get("style", "journey"), options.get("planet", "tour")
    if planet != "tour" and planet not in _ORRERY_BODIES[style]:
        raise cv.Invalid(f"orrery: the {style} style has no {planet}; its bodies: {', '.join(_ORRERY_BODIES[style])}, "
                         f"or tour for each in turn")
    return options


_effect("orrery", cv.Schema({
    cv.Optional("style"): cv.one_of("journey", "orbit", lower=True),
    cv.Optional("planet"): _tour("sun", *_ORRERY_PLANETS, "moon"),
    cv.Optional("hud"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}).add_extra(_orrery_body), sources=["orrery_globes.cpp", "orrery_globes.h", "orrery_journey.cpp", "orrery_journey.h",
                                     "orrery_low.cpp", "orrery_low.h", "orrery_sky.cpp", "orrery_sky.h",
                                     "orrery_art.h"])


@registry.option_kind("choice", choices=["dynamic", *(f"{tenth / 10:g}" for tenth in range(5, 16))])
def _zoom_level(value):
    """A number, or dynamic; the C++ reads the text. The test bench offers a few of the numbers."""
    text = str(value).lower()
    if text == "dynamic":
        return text
    try:
        zoom = float(text)
    except ValueError:
        zoom = 0
    if not 0.5 <= zoom <= 1.5:
        raise cv.Invalid(f"zoom_level: {value} is not dynamic nor a number from 0.5 to 1.5")
    return f"{zoom:g}"


# getaway: a city seen from the sky, whose buildings lean as the eye goes by, and a car on the run: the alarm, up to
# four stars, the police, a helicopter, a road block to leap over, the paint shop. Another job every 50 s; nobody is
# hurt. time: day (the default), night or cycling (a whole day in two jobs). zoom_level: 0.5 (more city, more cars) to
# 1.5, 1 by default, or dynamic (the faster the car, the higher the eye). district: tour (the three in turn, the
# default) or the one to stay in. hud: the stars, the money and the pager, on by default. speed: pace of the whole
# scene, 1 = as designed.
_effect("getaway", cv.Schema({
    cv.Optional("time"): cv.one_of("day", "night", "cycling", lower=True),
    cv.Optional("zoom_level"): _zoom_level,
    cv.Optional("district"): _tour("downtown", "suburbs", "harbour"),
    cv.Optional("hud"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}), sources=["getaway_chase.cpp", "getaway_chase.h", "getaway_city.cpp", "getaway_city.h", "getaway_garage.cpp",
             "getaway_garage.h", "getaway_picture.cpp", "getaway_picture.h", "getaway_scenery.cpp",
             "getaway_scenery.h", "getaway_view.cpp", "getaway_view.h", "getaway_art.h"])

# fretboard: notes of five colours come down the neck of a guitar and are struck on the beat, before a band on its
# stage; it plays by itself, a song every 50 s. orientation: vertical (the default: the neck in perspective in the
# middle, the band on both sides) or horizontal (the neck along the display, the notes from the right, the band above).
# stage: tour (club, arena, festival in turn, the default) or the one to stay on. hud: the score, the multiplier, the
# streak, the needle and the calls, on by default (the title and the result stay without it). speed: pace of the whole
# scene, 1 = as designed.
_effect("fretboard", cv.Schema({
    cv.Optional("orientation"): cv.one_of("vertical", "horizontal", lower=True),
    cv.Optional("stage"): _tour("club", "arena", "festival"),
    cv.Optional("hud"): cv.boolean,
    cv.Optional("speed"): registry.SPEED,
}), sources=["fretboard_song.cpp", "fretboard_song.h", "fretboard_stage.cpp", "fretboard_stage.h",
             "fretboard_neck.cpp", "fretboard_neck.h", "fretboard_art.h"])

# war_room: the end of the world. style: phosphor (a green phosphor screen, the default: DEFCON 5 to 1, missiles over the map
# of the world, a mushroom cloud, GAME OVER; a round every 42 s), cinema (a red alert and its countdown, the launch of a
# missile, its fall on a city; 43.5 s) or archive (the same launch and city on an old brown reel, after its leader; 34.5 s).
# speed: pace of the whole scene, 1 = as designed.
_effect("war_room", cv.Schema({
    cv.Optional("style"): cv.one_of("phosphor", "cinema", "archive", lower=True),
    cv.Optional("speed"): registry.SPEED,
}), sources=["war_room_kit.cpp", "war_room_kit.h", "war_room_film.cpp", "war_room_film.h", "war_room_art.h"])

# ducks: cartoon ducks, by themselves. style: pond (a mother and her ducklings, the default), bath (rubber ducks on the
# waves of a bathtub), dance (a troupe under a mirror ball), squadron (in formation over the fields) or popart (large
# portraits that talk in turn). ducks: how many of them, 2 to 9, 6 by default (the ducklings of the pond; at most 7 in the
# dance; 2 to 6 portraits). costume: random (the default: each its own), none, or the one they all wear. quack: what they
# say, quack (the default), coin (in French) or none. gags: on by default, what happens to them every 10 to 13 s (the pond,
# the squadron), the large wave of the bath, the wave of the dancers, the portraits that look away. speed: pace of the
# whole scene, 1 = as designed. Three options are not of every style, and are refused in the others: plumage, mixed by
# default or the one of all of them (not popart, which has its inks); time, cycling by default (a day in 96 s) or an hour
# that stays (pond, squadron); bubbles, 0 to 30, 14 by default (bath).
_DUCKS_OPTIONS_OF = {"plumage": ("pond", "bath", "dance", "squadron"), "time": ("pond", "squadron"),
                     "bubbles": ("bath",)}


def _ducks_options(options):
    style = options.get("style", "pond")
    for option, styles in _DUCKS_OPTIONS_OF.items():
        if option in options and style not in styles:
            raise cv.Invalid(f"ducks: the {style} style has no {option}, only {', '.join(styles)}: remove it")
    return options


_effect("ducks", cv.Schema({
    cv.Optional("style"): cv.one_of("pond", "bath", "dance", "squadron", "popart", lower=True),
    cv.Optional("ducks"): cv.int_range(2, 9),
    cv.Optional("plumage"): cv.one_of("mixed", "yellow", "white", "mallard", "pink", "blue", lower=True),
    cv.Optional("costume"): cv.one_of("random", "none", "party", "crown", "top_hat", "pirate", "cap", "propeller",
                                      "viking", "santa", "bow", "shades", lower=True),
    cv.Optional("time"): cv.one_of("cycling", "day", "sunset", "night", lower=True),
    cv.Optional("quack"): cv.one_of("quack", "coin", "none", lower=True),
    cv.Optional("gags"): cv.boolean,
    cv.Optional("bubbles"): cv.int_range(0, 30),
    cv.Optional("speed"): registry.SPEED,
}).add_extra(_ducks_options), sources=["ducks_kit.cpp", "ducks_kit.h", "ducks_figure.cpp", "ducks_figure.h",
                                       "ducks_scenes.h", "ducks_pond.cpp", "ducks_bath.cpp", "ducks_dance.cpp",
                                       "ducks_squadron.cpp", "ducks_popart.cpp"])

# llamas: llamas graze under the Andes, a baby runs around its mother; every 32 s one gallops across the front, and may fall
# on its nose, or comes right up to the glass and spits a jet of water, or blows a bubble of gum. Plain coats, and rare
# ones (an Inca hat and blanket, a pinata, a shorn one, a fringe). style: pixel (outlines and three tones, the default),
# wool (soft volumes) or weaving (the whole scene as an Andean blanket). speed: pace of the whole scene, 1 = as designed.
_effect("llamas", cv.Schema({
    cv.Optional("style"): cv.one_of("pixel", "wool", "weaving", lower=True),
    cv.Optional("speed"): registry.SPEED,
}), sources=["llamas_model.cpp", "llamas_model.h", "llamas_scenery.cpp", "llamas_scenery.h"])
# beach: rest by the sea. Nessie goes by once a minute, dressed otherwise every time (a tartan beret, her baby, sunglasses
# and a rubber ring, or nothing). scene: cove (a day in three minutes, from noon to a night by the fire, a llama in a
# hammock, the default), sky (a lagoon from above, the swell, parasols) or waterline (half in the water, corals below).
# speed: pace of the whole scene, 1 = as designed.
_effect("beach", cv.Schema({
    cv.Optional("scene"): cv.one_of("cove", "sky", "waterline", lower=True),
    cv.Optional("speed"): registry.SPEED,
}), sources=["beach_kit.cpp", "beach_kit.h", "beach_art.h", "beach_scenes.h", "beach_cove.cpp", "beach_sky.cpp",
             "beach_waterline.cpp"])

# sweep: a bar of light sweeping across the display and back.
# speed: pace of the sweep, 1 = one way and back in 4 s.
_effect("sweep", cv.Schema({cv.Optional("speed"): registry.SPEED}))

CONFIG_SCHEMA = cv.Schema({})
