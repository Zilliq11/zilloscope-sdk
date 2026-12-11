"""Writes vectors.txt from the cases below, the expected values computed apart from the C++
(components/zilloscope_mode_flights/flights_contract.h) by the integration's own implementation of the contract
(integrations/zilloscope-flights/custom_components/zilloscope_flights/contract.py: its writer makes the texts, its
reader and its integer arithmetic the expected values). The integration's tests check that this file still comes out
the same.

    python3 tests/flights/make_vectors.py [--check]
"""
import importlib.util
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
CONTRACT = ROOT / "integrations" / "zilloscope-flights" / "custom_components" / "zilloscope_flights" / "contract.py"

spec = importlib.util.spec_from_file_location("flights_contract", CONTRACT)
contract = importlib.util.module_from_spec(spec)
sys.modules["flights_contract"] = contract
spec.loader.exec_module(contract)
Aircraft, Reading = contract.Aircraft, contract.Reading

HEADER = """\
# The flights contract, version 1 (components/zilloscope_mode_flights/flights_contract.h), checked by
# tests/contracts_test.cpp natively and in WebAssembly, and by the integration's tests
# (integrations/zilloscope-flights/tests/test_contract.py). Written by make_vectors.py from the integration's
# contract.py (its writer makes the texts; its reader and its integer arithmetic the expected values); edit the cases
# there, not here. Fields separated by |; \\s a space, \\xHH a byte, \\| a bar, \\\\ a backslash; - empty.
#
#   parse | <text> | <time> <radius> <state> <resume> <tracked> <count> [/ <hex> <east> <north> <track> <speed>
#                    <altitude> <vertical> <callsign> <registration> <type> <operator> <from> <to> <category>
#                    <flags>]...                                         or: refused <why>
#   move | <east hm> <north hm> <track> <speed kt> <time ms> <epoch ms> | <east m> <north m>
#   blend | <from east> <from north> <to east> <to north> <since ms> <blend ms> | <east m> <north m>
#   approach | <east m> <north m> <track> <speed kt> | <time ms> <miss m> <along m>     or: unknown
#   distance | <east m> <north m> | <m>
#   compass | <east m> <north m> | <eighth>
#   heading | <track> | <eighth>
#   sin | <degrees> | <sin x 16384> <cos x 16384>
"""


def escape(data: bytes) -> str:
    out = []
    for byte in data:
        c = chr(byte)
        if c == " ":
            out.append("\\s")
        elif c == "|":
            out.append("\\|")
        elif c == "\\":
            out.append("\\\\")
        elif 0x21 <= byte < 0x7f:
            out.append(c)
        else:
            out.append(f"\\x{byte:02x}")
    return "".join(out)


def field(value) -> str:
    """A word of the expected values: - when empty or unknown; a real '-' as \\x2d."""
    if value is None or value == "":
        return "-"
    text = str(value)
    if text == "-":
        return "\\x2d"
    return escape(text.encode("utf-8", errors="surrogateescape"))


def dump(reading) -> str:
    words = [str(reading.time_ms), str(reading.radius_km), reading.state, field(reading.resume_ms),
             field(reading.tracked), str(len(reading.aircraft))]
    for a in reading.aircraft:
        altitude = "G" if a.ground else field(a.altitude_ft)
        flags = ("E" if a.emergency else "") + ("M" if a.military else "")
        words += ["/", a.hex, str(a.east_hm), str(a.north_hm), field(a.track), field(a.speed_kt), altitude,
                  field(a.vertical_fpm), field(a.callsign), field(a.registration), field(a.type), field(a.operator),
                  field(a.origin), field(a.destination), field(a.category), field(flags)]
    return " ".join(words)


def parse_line(comment: str, text: bytes) -> list:
    try:
        expected = dump(contract.parse(text.decode("utf-8", errors="surrogateescape")))
    except contract.Refused as refused:
        expected = f"refused {refused.args[0]}"
    return [f"# {comment}", f"parse | {escape(text)} | {expected}"]


AFR = Aircraft("39856f", -123, 456, 271, 450, 35000, False, -64, "AFR1234", "F-GKXA", "A320", "Air France", "CDG",
               "LIS", "A3")
GLIDER = Aircraft("dd1f07", 18, -9, 95, 45, 2600, False, 200, "FCLGS", "F-CLGS", "GLID", "", "", "", "B1")
LIGHT = Aircraft("3a51c2", 25, 3, None, None, None, True, None, "", "F-GHRT", "DR40", "", "", "", "A1")
EMERGENCY = Aircraft("4ca1f0", -100, 180, 160, 290, 9000, False, -1800, "RYR81FD", "EI-DWL", "B738", "Ryanair", "STN",
                     "MAD", "A3", emergency=True)
MILITARY = Aircraft("3b7543", -300, 300, 140, 330, 18000, False, 0, "CTM2041", "F-RAJA", "A400", "French Air Force",
                    "EVX", "TLS", "A5", military=True)


def written(reading) -> bytes:
    return contract.write(reading).encode("utf-8")


def parse_cases() -> list:
    lines = []
    lines += parse_line("the writer: an airliner, a glider, a light aircraft on the ground; ordered by distance, "
                        "the tracked index following its aircraft (the closest airborne, as the integration chooses: "
                        "its tests build this text from a source's aircraft)",
                        written(Reading(1765467000000, 50, "ok", tracked=1, aircraft=[AFR, GLIDER, LIGHT])))
    lines += parse_line("an emergency and a military aircraft; nothing tracked",
                        written(Reading(1765467010000, 80, "ok", aircraft=[EMERGENCY, MILITARY])))
    lines += parse_line("the source refuses until a time: limit and resume",
                        written(Reading(1765467020000, 40, "limit", resume_ms=1765470600000, aircraft=[AFR])))
    lines += parse_line("the source cannot be read: error, the last aircraft",
                        written(Reading(1765467030000, 40, "error", tracked=0, aircraft=[GLIDER])))
    lines += parse_line("the switch is off: no aircraft", written(Reading(1765467040000, 40, "off")))
    lines += parse_line("nobody in the perimeter", written(Reading(1765467050000, 500, "ok")))
    many = [Aircraft(f"4{i:05x}", 100 * i - 900, 50 - 7 * i, i * 20, 200 + i, 1000 * i, False, 0, f"TST{i}")
            for i in range(20)]
    lines += parse_line("20 aircraft: the writer keeps the 16 closest", written(Reading(1765467060000, 120, "ok",
                                                                                         tracked=5, aircraft=many)))
    long = Aircraft("440005", 9999, -9999, 359, 2000, 99999, False, 20000, "ABCDEFGHIJ", "REG-1234567",
                    "LONGTYPE", "Operator, with; separators\nand more text", "LFPGX", "LIRFX", "A3X")
    lines += parse_line("the writer cleans and cuts the texts", written(Reading(1765467070000, 100, "ok",
                                                                                aircraft=[long])))
    lines += parse_line("an accent in an operator, cut by the writer between characters",
                        written(Reading(1765467080000, 40, "ok", aircraft=[
                            Aircraft("3c6dd4", 40, -360, 350, 410, 24000, False, 2100, "EZY43MP", "G-UZHA", "A20N",
                                     "Société Aéronautique Française", "BOD", "LGW", "A3")])))
    # Texts written by hand: what another writer, or a later one, could send.
    lines += parse_line("a line that is not an aircraft is left out, the tracked index follows the lines written",
                        b"v1;1765467090000;40;ok;;2\n39856f,-123,456,271,450,35000,-64,AFR1234,,,,,,,\n"
                        b"zzzzzz,1,1,,,,,,,,,,,,\ndd1f07,18,-9,95,45,2600,200,FCLGS,,,,,,,")
    lines += parse_line("the tracked aircraft's line left out: none tracked",
                        b"v1;1765467090000;40;ok;;1\n39856f,-123,456,271,450,35000,-64,AFR1234,,,,,,,\n"
                        b"dd1f07,99999,0,,,,,,,,,,,,")
    lines += parse_line("fields after the last ones (a later v1), and Windows line ends",
                        b"v1;1765467090000;40;ok;;0;later\r\n39856f,-123,456,271,450,35000,-64,AFR1234,F-GKXA,A320,"
                        b"Air France,CDG,LIS,A3,EX,later,more\r\n")
    lines += parse_line("a track, a speed, an altitude out of their ranges: the line left out",
                        b"v1;1765467090000;40;ok;;\n39856f,0,0,360,450,35000,,,,,,,,,\n39856f,0,0,0,2001,0,,,,,,,,,\n"
                        b"39856f,0,0,0,0,100000,,,,,,,,,\n39856f,0,0,0,0,-2001,,,,,,,,,\n39856f,10001,0,,,,,,,,,,,,")
    lines += parse_line("a non-ICAO address (TIS-B), an upper case one (left out), unknown flags",
                        b"v1;1765467090000;40;ok;;\n~4ca1f0,5,5,,,,,,,,,,,,XZ\n4CA1F0,5,5,,,,,,,,,,,,")
    lines += parse_line("too few fields: left out", b"v1;1765467090000;40;ok;;\n39856f,1,2,3")
    lines += parse_line("a text cut inside a character by another writer: the display cuts the bytes",
                        b"v1;1765467090000;40;ok;;\n39856f,1,2,,,,,,,,ABCDEFGHIJKLMNOPQRSTUVW\xc3\xa9,,,,")
    lines += parse_line("an empty text", b"")
    lines += parse_line("another version", b"v2;1765467090000;40;ok;;")
    lines += parse_line("not a header", b"39856f,1,2,,,,,,,,,,,,")
    lines += parse_line("a header too short", b"v1;1765467090000;40;ok")
    lines += parse_line("a radius out of its range", b"v1;1765467090000;0;ok;;")
    lines += parse_line("a time that is not a number", b"v1;soon;40;ok;;")
    lines += parse_line("an unknown state", b"v1;1765467090000;40;paused;;")
    lines += parse_line("a text too long", b"v1;1765467090000;40;ok;;\n" + b"39856f,1,2,,,,,,,,,,,,\n" * 100)
    return lines


def kinematics() -> list:
    lines = ["", "# an aircraft moved forward: along its track at its speed, 0 to 150 s; as measured without a track"]
    for east, north, track, speed, time_ms, epoch in [
            (0, 0, 0, 450, 1000, 11000), (0, 0, 90, 450, 1000, 11000), (-123, 456, 271, 450, 1000, 31000),
            (18, -9, 95, 45, 1000, 61000), (5000, -5000, 225, 120, 0, 150000), (5000, -5000, 225, 120, 0, 400000),
            (0, 0, 45, 300, 50000, 10000), (10, 20, None, 300, 0, 60000), (10, 20, 30, None, 0, 60000),
            (-10000, 10000, 359, 2000, 0, 150000), (7, -3, 180, 1, 0, 33)]:
        a = Aircraft("39856f", east, north, track, speed)
        e, n = contract.position_at(a, time_ms, epoch)
        lines.append(f"move | {east} {north} {field(track)} {field(speed)} {time_ms} {epoch} | {e} {n}")
    lines += ["", "# from the previous reading's position to the new one's"]
    for case in [(0, 0, 1000, -2000, 0, 1000), (0, 0, 1000, -2000, 500, 1000), (0, 0, 1000, -2000, 333, 1000),
                 (0, 0, 1000, -2000, 1000, 1000), (0, 0, 1000, -2000, -50, 1000), (5, 5, 7, 9, 100, 0),
                 (-4000, 3000, 2000, -1000, 2999, 3000)]:
        e, n = contract.blend(case[0:2], case[2:4], case[4], case[5])
        lines.append("blend | " + " ".join(map(str, case)) + f" | {e} {n}")
    lines += ["", "# the closest approach to the home"]
    for east, north, track, speed in [
            (0, -5000, 0, 450), (0, 5000, 0, 450), (3000, -4000, 0, 120), (-2000, 0, 90, 95), (100, 100, 45, 300),
            (0, 0, 270, 200), (12000, 34000, 200, 452), (-95000, 1000, 90, 1), (-999999, 5, 90, 1), (500, 500, None, 300),
            (500, 500, 90, 0), (99999, -99999, 135, 2000)]:
        a = Aircraft("39856f", 0, 0, track, speed)
        result = contract.approach(a, (east, north))
        lines.append(f"approach | {east} {north} {field(track)} {field(speed)} | "
                     + ("unknown" if result is None else " ".join(map(str, result))))
    lines += ["", "# distance and direction from the home; an aircraft's drawing"]
    for e, n in [(0, 0), (3000, 4000), (-1, 0), (1000000, 1000000), (-7, -7)]:
        lines.append(f"distance | {e} {n} | {contract.distance_m((e, n))}")
    for e, n in [(0, 0), (0, 100), (41, 100), (42, 100), (100, 100), (100, 42), (100, -41), (0, -1), (-100, -100),
                 (-100, 0), (-41, 100), (-42, 100)]:
        lines.append(f"compass | {e} {n} | {contract.compass8((e, n))}")
    for track in [0, 22, 23, 44, 45, 67, 68, 180, 337, 338, 359]:
        lines.append(f"heading | {track} | {contract.heading8(track)}")
    for degrees in [0, 1, 30, 45, 89, 90, 91, 135, 180, 200, 270, 300, 359, 360, -90]:
        lines.append(f"sin | {degrees} | {contract.sin_q14(degrees)} {contract.cos_q14(degrees)}")
    return lines


def vectors() -> str:
    return HEADER + "\n" + "\n".join(parse_cases() + kinematics()) + "\n"


def main(argv) -> None:
    target = HERE / "vectors.txt"
    if "--check" in argv:
        if target.read_text(encoding="utf-8") != vectors():
            raise SystemExit("tests/flights/vectors.txt differs from what make_vectors.py writes")
        return
    target.write_text(vectors(), encoding="utf-8")
    print(f"{target}: {sum(1 for line in vectors().splitlines() if line and not line.startswith('#'))} vector(s)")


if __name__ == "__main__":
    main(sys.argv[1:])
