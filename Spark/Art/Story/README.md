# The story of SPARK

`story.json` is the single source: the panels before each level, the ending, the lines the lamps
(and, in level 4, the Warden) speak, and the `bible` for whoever writes the next chapter.

```sh
python3 Spark/Tools/story_gen.py            # story.json -> Source/Spark/Private/SparkStoryData.inl
python3 Spark/Tools/story_gen.py --check    # validate only; lists panels that have no picture yet
```

After the pictures change, run `Tools/Editor/import_story.py` in the editor (prints `IMPORT_STORY_OK`).

## Pictures

`panels/` holds the painted panels, 1920x1080 PNG, without any text in them. An image model painted them from renders
of the game's own models.
