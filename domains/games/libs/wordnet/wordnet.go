// Package wordnet reads Princeton WordNet's database files: enough to give a
// word its most common sense's gloss.
package wordnet

import (
	"bufio"
	"os"
	"path/filepath"
	"strconv"
	"strings"
)

// Entry is a word's most common sense. Base is the lemma an inflected word was
// defined through, empty when the word is a lemma itself.
type Entry struct {
	POS   string
	Gloss string
	Base  string
}

type pos struct{ file, name string }

// Tie order: the most frequent part of speech overall comes first.
var parts = []pos{{"noun", "noun"}, {"verb", "verb"}, {"adj", "adjective"}, {"adv", "adverb"}}

// Morphy's detachment rules, per part of speech.
var suffixes = map[string][][2]string{
	"noun": {{"s", ""}, {"ses", "s"}, {"xes", "x"}, {"zes", "z"}, {"ches", "ch"}, {"shes", "sh"}, {"men", "man"}, {"ies", "y"}},
	"verb": {{"s", ""}, {"ies", "y"}, {"es", "e"}, {"es", ""}, {"ed", "e"}, {"ed", ""}, {"ing", "e"}, {"ing", ""}},
	"adj":  {{"er", ""}, {"est", ""}, {"er", "e"}, {"est", "e"}},
}

type sense struct {
	tagged int
	gloss  string
}

// A synset's gloss, and the words it lists in lower case: a capitalized word
// is a proper name, which defines nothing in a word game.
type synset struct {
	gloss  string
	common map[string]bool
}

// parseSynset reads "offset lex_filenum ss_type w_cnt word lex_id...".
func parseSynset(head, gloss string) synset {
	ss := synset{gloss: trimGloss(gloss), common: map[string]bool{}}
	f := strings.Fields(head)
	if len(f) < 4 {
		return ss
	}
	n, err := strconv.ParseInt(f[3], 16, 32)
	if err != nil {
		return ss
	}
	for i := 0; i < int(n) && 5+2*i <= len(f); i++ {
		w := f[4+2*i]
		if j := strings.IndexByte(w, '('); j >= 0 { // adjective markers: "warm(a)"
			w = w[:j]
		}
		if w == strings.ToLower(w) {
			ss.common[w] = true
		}
	}
	return ss
}

type WordNet struct {
	senses     map[string]map[string]sense // part -> lemma -> first sense
	exceptions map[string]map[string][]string
}

func Load(dir string) (*WordNet, error) {
	w := &WordNet{senses: map[string]map[string]sense{}, exceptions: map[string]map[string][]string{}}
	for _, p := range parts {
		synsets := map[string]synset{}
		if err := eachLine(filepath.Join(dir, "data."+p.file), func(line string) {
			if i := strings.Index(line, " | "); i >= 0 {
				synsets[line[:strings.IndexByte(line, ' ')]] = parseSynset(line[:i], line[i+3:])
			}
		}); err != nil {
			return nil, err
		}
		senses := map[string]sense{}
		if err := eachLine(filepath.Join(dir, "index."+p.file), func(line string) {
			f := strings.Fields(line)
			// lemma pos synset_cnt p_cnt [ptr...] sense_cnt tagsense_cnt offset...
			if len(f) < 4 {
				return
			}
			ptrs, err := strconv.Atoi(f[3])
			if err != nil || len(f) < 7+ptrs {
				return
			}
			tagged, _ := strconv.Atoi(f[5+ptrs])
			for _, offset := range f[6+ptrs:] {
				if ss := synsets[offset]; ss.common[f[0]] {
					senses[f[0]] = sense{tagged, ss.gloss}
					return
				}
			}
		}); err != nil {
			return nil, err
		}
		w.senses[p.file] = senses
		exc := map[string][]string{}
		if err := eachLine(filepath.Join(dir, p.file+".exc"), func(line string) {
			if f := strings.Fields(line); len(f) >= 2 {
				exc[f[0]] = append(exc[f[0]], f[1:]...)
			}
		}); err != nil {
			return nil, err
		}
		w.exceptions[p.file] = exc
	}
	return w, nil
}

// Define gives a word's sense from the part of speech it is most often tagged
// with in WordNet's corpus. A word that is no lemma is defined through its
// base form, found as WordNet's own morphy does: exception list, then suffixes.
func (w *WordNet) Define(word string) (Entry, bool) {
	if e, ok := w.best(false, func(p pos) []string { return []string{word} }); ok {
		return e, true
	}
	return w.best(true, func(p pos) []string {
		bases := append([]string{}, w.exceptions[p.file][word]...)
		for _, s := range suffixes[p.file] {
			if strings.HasSuffix(word, s[0]) && len(word) > len(s[0]) {
				bases = append(bases, strings.TrimSuffix(word, s[0])+s[1])
			}
		}
		return bases
	})
}

func (w *WordNet) best(inflected bool, candidates func(pos) []string) (Entry, bool) {
	var best Entry
	most := -1
	for _, p := range parts {
		for _, lemma := range candidates(p) {
			s, ok := w.senses[p.file][lemma]
			if !ok || s.gloss == "" || s.tagged <= most {
				continue
			}
			most = s.tagged
			best = Entry{POS: p.name, Gloss: s.gloss}
			if inflected {
				best.Base = lemma
			}
		}
	}
	return best, most >= 0
}

// License is the notice WordNet's data files open with, one line per line.
func License(dir string) (string, error) {
	var b strings.Builder
	err := eachLine(filepath.Join(dir, "data.noun"), func(line string) {
		if !strings.HasPrefix(line, "  ") {
			return
		}
		text := strings.TrimSpace(line)
		if i := strings.IndexByte(text, ' '); i >= 0 {
			text = text[i+1:]
		} else {
			text = ""
		}
		b.WriteString(strings.TrimSpace(text) + "\n")
	})
	return b.String(), err
}

func trimGloss(g string) string {
	g = strings.TrimSpace(g)
	if i := strings.Index(g, `; "`); i > 0 {
		g = g[:i]
	}
	return strings.TrimSpace(strings.TrimSuffix(g, ";"))
}

func eachLine(path string, f func(string)) error {
	file, err := os.Open(path)
	if err != nil {
		return err
	}
	defer file.Close()
	s := bufio.NewScanner(file)
	s.Buffer(make([]byte, 1<<20), 1<<20)
	for s.Scan() {
		f(s.Text())
	}
	return s.Err()
}
