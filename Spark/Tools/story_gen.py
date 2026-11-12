#!/usr/bin/env python3
"""Writes Source/Spark/Private/SparkStoryData.inl from Art/Story/story.json.

    python3 Spark/Tools/story_gen.py            # write the .inl
    python3 Spark/Tools/story_gen.py --check    # only validate the json (and say which panel pictures are missing)

The json is the single source for the story as the game tells it: the painted panels before each
level, the ending, and the lines the lamps speak inside the levels (SparkStory.h). Fields read here:
levels[].speaker, levels[].intro[], levels[].lines[] (a string or {"text": ...}) and ending[].
Everything else in the file (bible, art briefs, cues) is for people.
"""
import json
import os
import sys

SPARK = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
SRC = os.path.join(SPARK, "Art", "Story", "story.json")
PANELS = os.path.join(SPARK, "Art", "Story", "panels")
DST = os.path.join(SPARK, "Source", "Spark", "Private", "SparkStoryData.inl")

LEVELS = 4                  # SparkData::Levels()
CAPTION_MAX = 112           # characters, line breaks not counted
LINE_MAX = 92
SECONDS = (3.0, 10.0)
PAN = 0.05                  # SparkStory.h: -0.05..0.05
ZOOM = (1.0, 1.15)


def cpp_string(text):
    """A C++ TEXT("...") literal. Escapes quotes, backslashes and control characters, writes anything
    outside printable ASCII as a universal character name, and keeps "??" from forming a trigraph."""
    out = []
    for ch in text:
        code = ord(ch)
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif ch == "\n":
            out.append("\\n")
        elif ch == "\t":
            out.append("\\t")
        elif ch == "\r":
            continue
        elif ch == "?" and out and out[-1] == "?":
            out.append("\\?")
        elif 32 <= code < 127:
            out.append(ch)
        elif code <= 0xFFFF:
            if code < 0xA0:
                raise ValueError("control character U+%04X in %r" % (code, text))
            out.append("\\u%04X" % code)
        else:
            out.append("\\U%08X" % code)
    return 'TEXT("%s")' % "".join(out)


def cpp_float(value):
    text = ("%.4f" % float(value)).rstrip("0")
    if text.endswith("."):
        text += "0"
    if text == "-0.0":
        text = "0.0"
    return text + "f"


def line_text(line):
    return line["text"] if isinstance(line, dict) else line


def validate(story):
    """Returns (errors, warnings)."""
    errors, warnings = [], []
    levels = story.get("levels", [])
    if len(levels) != LEVELS:
        errors.append("expected %d levels, found %d" % (LEVELS, len(levels)))
    seen = set()

    def panels(where, items, at_least):
        if len(items) < at_least:
            errors.append("%s: needs at least %d panel(s), has %d" % (where, at_least, len(items)))
        for i, p in enumerate(items):
            tag = "%s panel %d" % (where, i + 1)
            for key in ("image", "text", "seconds", "pan_x", "pan_y", "zoom"):
                if key not in p:
                    errors.append("%s: missing '%s'" % (tag, key))
            if any(key not in p for key in ("image", "text", "seconds", "pan_x", "pan_y", "zoom")):
                continue
            image = p["image"]
            if not image or not all(c.isalnum() or c == "_" for c in image):
                errors.append("%s: image %r must be a plain asset name (letters, digits, _), without .png" % (tag, image))
            if image in seen:
                errors.append("%s: image %s is used twice" % (tag, image))
            seen.add(image)
            if not p["text"].strip():
                errors.append("%s: empty caption" % tag)
            if len(p["text"].replace("\n", "")) > CAPTION_MAX:
                warnings.append("%s: caption is %d characters (aim for %d)" % (tag, len(p["text"].replace("\n", "")), CAPTION_MAX))
            if not SECONDS[0] <= p["seconds"] <= SECONDS[1]:
                errors.append("%s: seconds %s outside %s..%s" % (tag, p["seconds"], *SECONDS))
            if abs(p["pan_x"]) > PAN or abs(p["pan_y"]) > PAN:
                errors.append("%s: pan outside +-%s" % (tag, PAN))
            if not ZOOM[0] <= p["zoom"] <= ZOOM[1]:
                errors.append("%s: zoom %s outside %s..%s" % (tag, p["zoom"], *ZOOM))
            if not os.path.exists(os.path.join(PANELS, image + ".png")):
                warnings.append("%s: no picture yet (Art/Story/panels/%s.png)" % (tag, image))

    for n, level in enumerate(levels):
        where = "level %d" % (n + 1)
        if not str(level.get("speaker", "")).strip():
            errors.append("%s: missing speaker" % where)
        panels(where, level.get("intro", []), 1)
        lines = level.get("lines", [])
        if not lines:
            errors.append("%s: no lines" % where)
        for i, line in enumerate(lines):
            text = line_text(line)
            if not text.strip():
                errors.append("%s line %d: empty" % (where, i + 1))
            if "\n" in text:
                errors.append("%s line %d: lines are one line, no line breaks" % (where, i + 1))
            if len(text) > LINE_MAX:
                warnings.append("%s line %d: %d characters (aim for %d)" % (where, i + 1, len(text), LINE_MAX))
    panels("ending", story.get("ending", []), 1)
    return errors, warnings


def panel_row(p):
    return "{ %s, %s, %s, %s, %s, %s }" % (cpp_string(p["image"]), cpp_string(p["text"]), cpp_float(p["seconds"]),
                                           cpp_float(p["pan_x"]), cpp_float(p["pan_y"]), cpp_float(p["zoom"]))


def panel_array(name, items):
    rows = ",\n".join("\t" + panel_row(p) for p in items)
    return "static const FSparkPanel %s[] = {\n%s\n};\n" % (name, rows)


def generate(story):
    levels = story["levels"]
    out = ["// Generated by Tools/story_gen.py from Art/Story/story.json. Edit the json, not this file.\n"]
    for n, level in enumerate(levels):
        out.append(panel_array("Intro%d" % n, level["intro"]))
    out.append(panel_array("EndingPanels", story["ending"]))
    out.append("static const TConstArrayView<FSparkPanel> IntroTable[] = { %s };\n"
               % ", ".join("MakeArrayView(Intro%d)" % n for n in range(len(levels))))
    for n, level in enumerate(levels):
        rows = ",\n".join("\t" + cpp_string(line_text(line)) for line in level["lines"])
        out.append("static const TCHAR* const Lines%d[] = {\n%s\n};\n" % (n, rows))
    out.append("static const TConstArrayView<const TCHAR*> LineTable[] = { %s };\n"
               % ", ".join("MakeArrayView(Lines%d)" % n for n in range(len(levels))))
    out.append("static const TCHAR* const SpeakerTable[] = { %s };\n"
               % ", ".join(cpp_string(level["speaker"]) for level in levels))
    return "".join(out)


def main():
    with open(SRC, encoding="utf-8") as f:
        story = json.load(f)
    errors, warnings = validate(story)
    for w in warnings:
        print("warning:", w)
    for e in errors:
        print("ERROR:", e)
    if errors:
        return 1
    if "--check" in sys.argv[1:]:
        print("story.json is valid")
        return 0
    text = generate(story)
    with open(DST, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    panels = sum(len(level["intro"]) for level in story["levels"]) + len(story["ending"])
    lines = sum(len(level["lines"]) for level in story["levels"])
    print("wrote %s: %d panels, %d lines" % (os.path.relpath(DST, SPARK), panels, lines))
    return 0


if __name__ == "__main__":
    sys.exit(main())
