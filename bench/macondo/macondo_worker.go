package main

import (
	"bufio"
	"encoding/csv"
	"fmt"
	"io"
	"os"
	"strings"
	"time"

	"github.com/domino14/macondo/board"
	"github.com/domino14/macondo/cross_set"
	"github.com/domino14/macondo/move"
	"github.com/domino14/macondo/movegen"
	"github.com/domino14/word-golib/config"
	"github.com/domino14/word-golib/kwg"
	"github.com/domino14/word-golib/tilemapping"
)

func check(err error) {
	if err != nil {
		panic(err)
	}
}

type position struct {
	name string
	gen  *movegen.GordonGenerator
	rack *tilemapping.Rack
}

func main() {
	cfg := &config.Config{DataPath: os.Getenv("MACONDO_DATA")}
	graph, err := kwg.LoadKWG(cfg, os.Getenv("SOLVER_KWG"), kwg.WithDistribution("english"))
	check(err)
	dist, err := tilemapping.EnglishLetterDistribution(cfg)
	check(err)
	verify := os.Getenv("VERIFY_PLAYS") == "1"
	alphabet := graph.GetAlphabet()
	in := bufio.NewReader(os.Stdin)
	var n, count int
	_, err = fmt.Fscan(in, &n)
	check(err)
	cases := make([]position, n)
	for i := range cases {
		var path, rack string
		_, err = fmt.Fscan(in, &path, &rack)
		check(err)
		file, err := os.Open(path)
		check(err)
		rows, err := csv.NewReader(file).ReadAll()
		check(err)
		check(file.Close())
		b := board.MakeBoard(board.CrosswordGameBoard)
		for row, cells := range rows {
			b.SetRow(row, strings.ReplaceAll(strings.Join(cells, ""), ".", " "), alphabet)
		}
		b.UpdateAllAnchors()
		cross_set.GenAllCrossSets(b, graph, dist)
		gen := movegen.NewGordonGenerator(graph, b, dist)
		gen.SetSortingParameter(movegen.SortByNone)
		if !verify {
			gen.SetPlayRecorder(func(_ movegen.MoveGenerator, _ *tilemapping.Rack, _, _ int, kind move.MoveType, _ int) {
				if kind == move.MoveTypePlay {
					count++
				}
			})
		}
		cases[i] = position{path, gen, tilemapping.RackFromString(rack, alphabet)}
	}
	out := bufio.NewWriter(os.Stdout)
	if verify {
		for _, p := range cases {
			for _, m := range p.gen.GenAll(p.rack, false) {
				if m.Action() != move.MoveTypePlay {
					continue
				}
				row, col, vertical := m.CoordsAndVertical()
				var squares []string
				for _, tile := range m.Tiles() {
					if tile != 0 {
						squares = append(squares, fmt.Sprintf("%d,%d,%s", row, col, tile.UserVisible(alphabet, false)))
					}
					if vertical {
						row++
					} else {
						col++
					}
				}
				fmt.Fprintf(out, "%s\t%s\n", p.name, strings.Join(squares, "/"))
			}
		}
		check(out.Flush())
		return
	}
	fmt.Printf("ready %d\n", n)
	for {
		var i int
		if _, err := fmt.Fscan(in, &i); err == io.EOF {
			break
		} else {
			check(err)
		}
		p := &cases[i]
		count = 0
		start := time.Now()
		p.gen.GenAll(p.rack, false)
		elapsed := time.Since(start)
		fmt.Printf("%d %d %d 0\n", i, elapsed.Nanoseconds(), count)
	}
}
