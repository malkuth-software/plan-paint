# Language packs

Plan Paint selects the operating system's preferred supported language on first launch: GUI.Forms reads the preferred languages from the host (macOS, Windows, the Linux environment's `LANGUAGE` and locale, the browser's languages) and matches them to these packs, script by script. Settings > Language overrides this choice; restart the application after changing it. English is compiled into the application. Removing this directory cannot remove English.

Each other language is a GUI.Forms locale file named after its normalized language tag, for example `locales-fr-fr.xml`:

```xml
<?xml version="1.0" encoding="UTF-8"?>
<locale xml:lang="fr-fr" name="Français">
  <terms>
    <term name="open-ellipsis">Ouvrir…</term>
  </terms>
</locale>
```

Each `<term>` is keyed by its message's name, which the source declares together with its English: `tr("open-ellipsis", "Open…")`, or a line of `src/declared_messages.inc` for text that reaches a control as a value (tables of names, form labels, exception text). The text is the element's content, white space and line breaks kept; write `&amp;`, `&lt;` and `&gt;` for `&`, `<` and `>`. `name` is the language's own name; `direction="rtl"` marks a right-to-left language. Missing messages use their compiled English text. Invalid packs are omitted from the selector. The loader (GUI.Forms' message catalog, on GUI.Forms' bounded XML reader) refuses a pack with a repeated term, a mismatched file identity, more than 1 MiB or anything the reader does not accept (a DOCTYPE, an unknown entity, markup inside a term). A single term whose `{placeholders}` differ from its English message, or which holds a control character, is refused on its own and shows English; the refusal is written to the standard error stream. It never executes content.

`locales-en-us.xml` is the source pack: every message with its English, the template to start a new language from (copy it, set `xml:lang`, `name` and the file name, translate the terms). It is written from the source by GUI.Forms' `tools/message_packs.py template` and checked against it by `tools/message_packs.py check` (the `paint-language-catalogs` test); run `template` after adding a message or editing its English:

```sh
python3 <gui_forms>/tools/message_packs.py template --source src --declarations src/declared_messages.inc \
    --packs languages --built-in en-us --built-in-name "English (built in)"
```

Preserve product names, numeric limits, shortcut key names, named `{placeholders}`, leading/trailing spaces and paragraph breaks. Do not translate filenames, font-family identifiers or internal command IDs. User artwork text is never passed through the translation catalog. Run the `paint-language-catalogs` test after editing a pack.

A term written by a model rather than a translator carries `origin="model"` (`<term name="palette-glue" origin="model">Leim</term>`): search for it to review those terms, and remove the attribute once a person has checked the text. The loader ignores it.

The initial catalogs include menus, settings, tool descriptions, presets and the full in-app help. They were prepared with translation assistance and structural checks; independent native-speaker proofreading remains welcome, especially for specialized geometry and textile terms.

The catalog includes Simplified and Traditional Chinese, Japanese, German, Italian, French, Spanish, Hebrew, Persian, Arabic, Russian, Ukrainian, Nigerian Pidgin, Hindi, Bengali, Urdu, Punjabi in Gurmukhi and Shahmukhi scripts, Brazilian Portuguese, Indonesian, Swahili and Vietnamese. These are language choices, not nationality labels.
