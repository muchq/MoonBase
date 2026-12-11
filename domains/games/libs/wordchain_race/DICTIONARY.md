# Word Chains dictionary

`filtered_enable_words` supplies race validation and the graph shared by
single-player and both Mithril APIs.
The build subtracts exact lines from `archaic_variants.txt` and
`reviewed_variants.txt` from `enable1.txt`: ENABLE, the public-domain word
list (2000), vendored byte for byte from
[Peter Norvig's copy](https://norvig.com/ngrams/enable1.txt) (SHA-256
`61ba1392a5b6199dd161fae7b483cd262fb8a88c0d49bd2c9ecb6753e755697f`). Words
leave it through the lists, never by editing it. `archaic_variants_test`
checks that ENABLE still matches that hash, and that both lists are sorted,
unique, present in ENABLE, and disjoint from SCOWL's puzzle endpoints.

## Bulk exclusions

`archaic_variants.txt` starts with the ENABLE entries of 3–8 letters in
Kaikki's English Wiktionary extraction from October 30, 2026 (dump dated
October 1). A candidate requires every English sense to be an `alt_of`
sense tagged `archaic` or `obsolete`, or a `form_of` sense linked only to
excluded forms. The compressed English JSONL snapshot has SHA-256
`4d03b6cba283744756c57ff661c2c6cbfe34fcf8ff513a966576cf7d97e91a99`.
[Kaikki English extract](https://kaikki.org/dictionary/English/index.html)

Cross-check candidates for other senses and contemporary usage. The initial
review used SCOWL common words, Princeton WordNet 3.1, LibreOffice English
spellcheck dictionaries, and wordfreq 3.1.1 (English Zipf score of 2.5 or
higher) as signals to keep entries. Confirm each inflection by its own
senses or a source that links it to the archaic form. For example,
`eftsoons` has its own adverb senses and stays playable.

Specialized forms with current dictionary support also stay playable,
including `benzole`, `lentando`, `oscule`, and `pistache`.

- [Benzole](https://www.collinsdictionary.com/dictionary/english/benzol)
- [Lentando](https://www.merriam-webster.com/dictionary/lentando)
- [Oscule](https://www.collinsdictionary.com/dictionary/english/oscule)
- [Pistache](https://www.collinsdictionary.com/dictionary/english/pistache)

## Individual exclusions

`reviewed_variants.txt` records entries reviewed individually, with a source
for each spelling or inflection. A slur leaves play when the slur is its
everyday sense; a spelling with a common sense of its own stays.

| Entry | Evidence |
| --- | --- |
| `aals` | Excluded after multiplayer playtesting. Plural of `aal`, a tropical tree grown for dye. [Merriam-Webster](https://www.merriam-webster.com/dictionary/aal) |
| `abo`, `abos` | Excluded from play: an ethnic slur for an Aboriginal Australian. [Merriam-Webster](https://www.merriam-webster.com/dictionary/abo) |
| `bint`, `bints` | Excluded from play: a disparaging term for a woman. [Merriam-Webster](https://www.merriam-webster.com/dictionary/bint) |
| `cholo` | Excluded from play: usually a disparaging term for a Mexican American. [Merriam-Webster](https://www.merriam-webster.com/dictionary/cholo) |
| `cooly` | Excluded from play: a variant of `coolie`, an ethnic slur. [Merriam-Webster](https://www.merriam-webster.com/dictionary/coolie) |
| `coon`, `coons` | Excluded from play: a racial slur; `raccoon` stays playable. [Merriam-Webster](https://www.merriam-webster.com/dictionary/coon) |
| `cunt`, `cunts` | Excluded from play: an obscene, misogynist insult. [Merriam-Webster](https://www.merriam-webster.com/dictionary/cunt) |
| `dago`, `dagos` | Excluded from play: an ethnic slur. [Merriam-Webster](https://www.merriam-webster.com/dictionary/dago) |
| `darky` | Excluded from play: a racial slur. [Merriam-Webster](https://www.merriam-webster.com/dictionary/darky) |
| `dyke`, `dykes` | Excluded from play: a homophobic slur; the embankment `dike` stays playable. [Merriam-Webster](https://www.merriam-webster.com/dictionary/dyke) |
| `fag`, `faggy`, `fags` | Excluded from play: a homophobic slur; `fagot`, a bundle of sticks, stays playable. [Merriam-Webster](https://www.merriam-webster.com/dictionary/fag) |
| `gook`, `gooks` | Excluded from play: an ethnic slur. [Merriam-Webster](https://www.merriam-webster.com/dictionary/gook) |
| `gyp`, `gyps` | Excluded from play: from `Gypsy`, an ethnic slur; `gypsy` stays playable. [Merriam-Webster](https://www.merriam-webster.com/dictionary/gyp) |
| `homo`, `homos` | Excluded from play: a homophobic slur. [Merriam-Webster](https://www.merriam-webster.com/dictionary/homo) |
| `honky` | Excluded from play: a racial slur. [Merriam-Webster](https://www.merriam-webster.com/dictionary/honky) |
| `jew`, `jewed`, `jews` | Excluded from play: the lowercase verb, an antisemitic slur. [Merriam-Webster](https://www.merriam-webster.com/dictionary/jew) |
| `kafir` | Excluded from play: an ethnic slur in South Africa. [Merriam-Webster](https://www.merriam-webster.com/dictionary/kaffir) |
| `kike`, `kikes` | Excluded from play: an antisemitic slur. [Merriam-Webster](https://www.merriam-webster.com/dictionary/kike) |
| `lez`, `lezzy` | Excluded from play: a homophobic slur. [Merriam-Webster](https://www.merriam-webster.com/dictionary/lez) |
| `mick`, `micks` | Excluded from play: an ethnic slur for an Irish person. [Merriam-Webster](https://www.merriam-webster.com/dictionary/mick) |
| `nancy` | Excluded from play: a homophobic slur. [Merriam-Webster](https://www.merriam-webster.com/dictionary/nancy) |
| `odyls` | Plural of the obsolete variant `odyl`, from `odyle`. [Inflection](https://scrabble.merriam.com/finder/odyls) |
| `ofay`, `ofays` | Excluded from play: a racial slur. [Merriam-Webster](https://www.merriam-webster.com/dictionary/ofay) |
| `pommy` | Excluded from play: a disparaging term for a British person; `pom` stays playable. [Merriam-Webster](https://www.merriam-webster.com/dictionary/pommy) |
| `sade` | Excluded from play. It has a dialectal verb sense and a spelling of the Hebrew letter `sadhe`. [English Wiktionary](https://en.wiktionary.org/wiki/sade#English) |
| `sall` | Historical regional form of `shall`. [Yorkshire Historical Dictionary](https://yorkshiredictionary.york.ac.uk/words/sall) |
| `sambo` | Excluded from play: a racial slur. [Merriam-Webster](https://www.merriam-webster.com/dictionary/sambo) |
| `spaz` | Excluded from play: an ableist slur. [Merriam-Webster](https://www.merriam-webster.com/dictionary/spaz) |
| `spic`, `spics`, `spik`, `spiks` | Excluded from play: an ethnic slur; `spick`, as in spick-and-span, stays playable. [Merriam-Webster](https://www.merriam-webster.com/dictionary/spic) |
| `squaw` | Excluded from play: an ethnic slur. [Merriam-Webster](https://www.merriam-webster.com/dictionary/squaw) |
| `strown` | Past participle of the archaic variant `strow`, from `strew`. [Collins](https://www.collinsdictionary.com/dictionary/english/strow) |
| `swinneys` | Plural of the archaic variant `swinney`, from `sweeny`. [Inflection](https://scrabble.merriam.com/finder/swinneys) |
| `twat`, `twats` | Excluded from play: an obscene, misogynist insult. [Merriam-Webster](https://www.merriam-webster.com/dictionary/twat) |
| `woalds` | Plural of the obsolete variant `woald`, from the pigment sense of `weld`. [Inflection](https://scrabble.merriam.com/finder/woalds) |
| `wog`, `wogs` | Excluded from play: an ethnic slur. [Merriam-Webster](https://www.merriam-webster.com/dictionary/wog) |
| `wop`, `wops` | Excluded from play: an ethnic slur. [Merriam-Webster](https://www.merriam-webster.com/dictionary/wop) |
| `yid`, `yids` | Excluded from play: an antisemitic slur. [Merriam-Webster](https://www.merriam-webster.com/dictionary/yid) |
| `yonkers` | Lowercase plural of `yonker`, an obsolete form of `younker`. [English Wiktionary](https://en.wiktionary.org/wiki/yonkers#English) |
