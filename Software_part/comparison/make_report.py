# Generates TabuCol_Comparison.pdf  (python make_report.py)
import os
from reportlab.lib.pagesizes import A4
from reportlab.lib import colors
from reportlab.lib.units import mm
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.enums import TA_LEFT
from reportlab.platypus import (SimpleDocTemplate, Paragraph, Spacer, Table,
                                TableStyle, PageBreak, Preformatted, KeepTogether)
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont

FD = "C:/Windows/Fonts/"
pdfmetrics.registerFont(TTFont("Arial", FD + "arial.ttf"))
pdfmetrics.registerFont(TTFont("Arial-Bold", FD + "arialbd.ttf"))
pdfmetrics.registerFont(TTFont("Arial-Italic", FD + "ariali.ttf"))
pdfmetrics.registerFont(TTFont("Consolas", FD + "consola.ttf"))
from reportlab.pdfbase.pdfmetrics import registerFontFamily
registerFontFamily("Arial", normal="Arial", bold="Arial-Bold", italic="Arial-Italic",
                   boldItalic="Arial-Bold")

INK = colors.HexColor("#1f2933")
MUTED = colors.HexColor("#52606d")
ACCENT = colors.HexColor("#1d4e89")
RULE = colors.HexColor("#cbd2d9")
HEAD_BG = colors.HexColor("#e4ebf5")
ZEBRA = colors.HexColor("#f5f7fa")
NOTE_BG = colors.HexColor("#fff8e6")
C_H = colors.HexColor("#b35c00")   # Hertz
C_C = colors.HexColor("#2b7a3d")   # CoCoThink
C_G = colors.HexColor("#1d4e89")   # gcp_ahead

body = ParagraphStyle("body", fontName="Arial", fontSize=9.6, leading=13.4,
                      textColor=INK, spaceAfter=5)
small = ParagraphStyle("small", parent=body, fontSize=8.4, leading=11, spaceAfter=0)
cell = ParagraphStyle("cell", parent=body, fontSize=8.2, leading=10.6, spaceAfter=0)
cellb = ParagraphStyle("cellb", parent=cell, fontName="Arial-Bold")
h1 = ParagraphStyle("h1", fontName="Arial-Bold", fontSize=15, leading=19,
                    textColor=ACCENT, spaceBefore=10, spaceAfter=6, keepWithNext=1)
h2 = ParagraphStyle("h2", fontName="Arial-Bold", fontSize=11.5, leading=15,
                    textColor=INK, spaceBefore=8, spaceAfter=4, keepWithNext=1)
title = ParagraphStyle("title", fontName="Arial-Bold", fontSize=22, leading=27,
                       textColor=INK, spaceAfter=4)
subtitle = ParagraphStyle("subtitle", fontName="Arial", fontSize=11, leading=15,
                          textColor=MUTED, spaceAfter=14)
bullet = ParagraphStyle("bullet", parent=body, leftIndent=12, bulletIndent=2,
                        spaceAfter=2.5)
code = ParagraphStyle("code", fontName="Consolas", fontSize=7.6, leading=9.6,
                      textColor=INK, backColor=ZEBRA, borderPadding=(5, 6, 5, 6),
                      leftIndent=6, rightIndent=6, spaceBefore=4, spaceAfter=8)

def P(t, s=body): return Paragraph(t, s)
def B(items): return [Paragraph(i, bullet, bulletText="•") for i in items]
def c(t): return Paragraph(t, cell)
def cb(t): return Paragraph(t, cellb)
def tt(t): return f'<font face="Consolas" size="8.3">{t}</font>'
H = f'<font color="{C_H.hexval().replace("0x", "#")}"><b>Hertz</b></font>'
CC = f'<font color="{C_C.hexval().replace("0x", "#")}"><b>CoCoThink</b></font>'
G = f'<font color="{C_G.hexval().replace("0x", "#")}"><b>gcp_ahead</b></font>'

def table(rows, widths, header=True, first_col_bold=True):
    data = []
    for r_i, r in enumerate(rows):
        row = []
        for c_i, x in enumerate(r):
            if isinstance(x, str):
                st = cellb if (header and r_i == 0) or (first_col_bold and c_i == 0) else cell
                row.append(Paragraph(x, st))
            else:
                row.append(x)
        data.append(row)
    t = Table(data, colWidths=widths, repeatRows=1 if header else 0)
    style = [
        ("VALIGN", (0, 0), (-1, -1), "TOP"),
        ("LINEBELOW", (0, 0), (-1, -1), 0.4, RULE),
        ("LEFTPADDING", (0, 0), (-1, -1), 4), ("RIGHTPADDING", (0, 0), (-1, -1), 4),
        ("TOPPADDING", (0, 0), (-1, -1), 3), ("BOTTOMPADDING", (0, 0), (-1, -1), 3),
    ]
    if header:
        style += [("BACKGROUND", (0, 0), (-1, 0), HEAD_BG),
                  ("LINEBELOW", (0, 0), (-1, 0), 0.8, ACCENT)]
    for i in range(1 if header else 0, len(rows)):
        if (i % 2 == 0):
            style.append(("BACKGROUND", (0, i), (-1, i), ZEBRA))
    t.setStyle(TableStyle(style))
    return t

def note(text):
    t = Table([[Paragraph(text, small)]], colWidths=[174 * mm])
    t.setStyle(TableStyle([("BACKGROUND", (0, 0), (-1, -1), NOTE_BG),
                           ("LINEBEFORE", (0, 0), (0, -1), 2.5, C_H),
                           ("LEFTPADDING", (0, 0), (-1, -1), 8),
                           ("TOPPADDING", (0, 0), (-1, -1), 5),
                           ("BOTTOMPADDING", (0, 0), (-1, -1), 5)]))
    return t

def footer(canv, doc):
    canv.saveState()
    canv.setFont("Arial", 7.5)
    canv.setFillColor(MUTED)
    canv.drawString(18 * mm, 10 * mm, "TabuCol implementations: comparison")
    canv.drawRightString(A4[0] - 18 * mm, 10 * mm, f"{doc.page}")
    canv.restoreState()

W = 174 * mm
S = []

# ---------------------------------------------------------------- title
S += [P("TabuCol implementations: a code-level comparison", title),
      P("tabucol_hertz.c, CoCoThink TabuCol, and gcp_ahead tabu_col: algorithm, data "
        "structures, operation complexity, and behavioural differences", subtitle)]

S.append(table([
    ["Name used here", "Source analysed", "Language", "Origin"],
    [H, tt("Software_part/tabucol_hertz.c") + " (solve(), lines 108–296; main())",
     "C (C99, VLAs)", "Your implementation, following Hertz &amp; de Werra (1987)"],
    [CC, tt("CoCoThink_Tabucol/TabuCol.cpp/.h, UndiGraph.*, main.cpp"),
     "C++", "Guan, 2020 (CoCoThink repository)"],
    [G, tt("gcp_ahead/LocalSearchAlgorithm.cpp") + " tabu_col(), lines 642–769, plus "
     + tt("Solution.cpp") + " and " + tt("utils.hpp"),
     "C++17", "Cyril Grelier, gcp_ahead (AHEAD project)"],
], [30 * mm, 70 * mm, 24 * mm, 50 * mm]))
S.append(Spacer(1, 6))
S.append(P("Only the plain TabuCol variant is analysed for each code base. "
           + tt("tabucol_hertz_bitbase.c") + " and gcp_ahead's " + tt("tabu_col_optimized")
           + " are out of scope. There is no " + tt("tabucol2") + " in the CoCoThink "
           "folder, so " + tt("TabuCol.cpp") + " is the only CoCoThink version analysed. "
           "This is a static analysis: nothing was compiled or timed.", small))

S.append(P("Notation", h2))
S.append(table([
    ["Symbol", "Meaning"],
    [tt("n, m, k"), "Number of vertices, number of edges, number of colors"],
    [tt("deg(v), Δ"), "Degree of vertex v, maximum degree"],
    [tt("C"), "Set of conflicting vertices (vertices with at least one same-colored neighbor); |C| ≤ n"],
    [tt("f"), "Objective: number of conflicting (monochromatic) edges"],
    [tt("γ[v][c]"), "Adjacent-color table: number of neighbors of v that have color c. Called "
     + tt("conflict_matrix") + " in Hertz, " + tt("adjColTab") + " in CoCoThink, and "
     + tt("_conflicts") + " in gcp_ahead"],
    [tt("T, r, I"), "Hertz parameters: fixed tabu tenure, neighbors sampled per iteration (rep), max iterations"],
], [28 * mm, 146 * mm]))

# ---------------------------------------------------------------- 1. common
S.append(P("1. What the three implementations share", h1))
S.append(P("All three solve the <i>k-fixed</i> penalty formulation of graph coloring. "
           "With k fixed, they minimise the number of conflicting edges f over complete "
           "(possibly improper) k-colorings and stop when f = 0. All three use the same "
           "local-search core from Hertz &amp; de Werra:"))
S += B([
    "<b>Neighbourhood.</b> A move is a pair (v, c): recolor vertex v with a color c "
    "different from its current one. Only conflicting vertices (v in C) are considered.",
    "<b>Incremental evaluation with γ.</b> All three keep a table γ[v][c] of how many "
    "neighbors of v have color c. The gain of a move is "
    "<b>Δf(v,c) = γ[v][c] − γ[v][col(v)]</b>, which takes O(1) to evaluate. None of them "
    "recomputes f from scratch during the search.",
    "<b>Update in O(deg(v)).</b> After moving v from color a to color b, every neighbor u "
    "gets γ[u][a]−− and γ[u][b]++. f is updated by adding Δf.",
    "<b>Tabu attribute.</b> The forbidden attribute is the pair (v, old color): v may not "
    "return to the color it just left until the tenure expires.",
    "<b>Aspiration.</b> All three have an aspiration rule that can override tabu status, "
    "although the rules differ (Section 4).",
    "<b>Moves always applied.</b> A move is applied every iteration even if it makes f "
    "worse. None of them restarts from a new solution within a run.",
    "<b>Same initial-coloring idea.</b> Hertz and CoCoThink start from a uniformly random "
    "coloring, and γ and f are built in O(n + m). gcp_ahead's \"random\" initialization is "
    "actually a randomized greedy coloring reduced to k colors (Section 3.3).",
])

# ---------------------------------------------------------------- 2. summary table
S.append(P("2. Side-by-side summary", h1))
S.append(table([
    ["Aspect", H, CC, G],
    ["Move search strategy",
     "<b>Random sampling</b>: draws random (v in C, c ≠ col(v)) moves, up to r of them, "
     "and stops at the first improving one. Takes the best of the sampled moves.",
     "<b>Full scan</b> of all (v in C, c) moves. Takes the best move; ties broken uniformly at random.",
     "<b>Full scan</b> of all (v in C, c) moves. Takes the best move; ties broken uniformly at random."],
    ["Tabu list structure",
     "Circular FIFO of length T: two arrays " + tt("vertex_tabu_list[T]") + " and "
     + tt("color_tabu_list[T]") + ".",
     "n × k matrix " + tt("tabuTenure[v][c]") + " holding the iteration at which the move "
     "becomes allowed again.",
     "n × k matrix " + tt("tabu_matrix[v][c]") + " (" + tt("long") + "), same meaning."],
    ["Tabu test cost", "O(T) linear scan", "O(1)", "O(1)"],
    ["Tenure", "Fixed: T (command-line argument)",
     "Dynamic: f + rand()%10, i.e. U[0,9] + current number of conflicting edges",
     "Dynamic: U[0,10] + floor(0.6·|C|), the Galinier–Hao formula (α = 0.6, random 0–10 from tabu_col.json)"],
    ["Aspiration",
     "Hertz aspiration function A(z): a move is accepted if f' ≤ A(f), and then "
     "A(f) := f' − 1. A is initialised to A(z) = z − 1.",
     "A tabu move is allowed if f + Δ &lt; bestF <i>and</i> Δ &lt; the best non-tabu Δ.",
     "A tabu move is allowed if f + Δ &lt; best_found (the best penalty seen at this k)."],
    ["Conflict set C",
     "Rebuilt every iteration into " + tt("conflict_buffer") + " (O(n)).",
     "Not stored; the scan tests γ[v][col(v)] &gt; 0 for every v.",
     "Kept as a sorted " + tt("std::vector") + " " + tt("_conflicting_vertices")
     + ", updated on every move. The scan still loops over all n vertices."],
    ["Δ storage", "Computed on demand from γ", "Computed on demand from γ",
     "Precomputed table " + tt("_deltas[c][v]") + ", updated on every move."],
    ["Graph storage",
     "n × n " + tt("int") + " array used as adjacency lists (row v = neighbors, plus " + tt("edge_count[v]") + ")",
     tt("vector&lt;int&gt;[n]") + " adjacency lists",
     tt("vector&lt;vector&lt;int&gt;&gt;") + " neighborhood lists <i>and</i> an n × n "
     + tt("vector&lt;bool&gt;") + " adjacency matrix"],
    ["RNG", tt("rand()") + ", " + tt("srand(1792829547)"), tt("rand()") + ", never seeded (seed 1)",
     tt("std::mt19937") + ", seeded from " + tt("-r") + " (default 9)"],
    ["Stopping rule", "f = 0, or I iterations", "f = 0, or maxIter iterations",
     "Legal at the target k, or max_iterations, or time limit (s)"],
    ["k handling", "Fixed k", "Fixed k (" + tt("setColrNum") + " exists but is never used)",
     "Fixed k (" + tt("-T true") + "), or k decreasing from the greedy result (" + tt("-T false") + ")"],
    ["Initial solution", "Random", "Random", "" + tt("greedy_random") + " (a legal coloring that usually uses more than k colors), then reduced to k colors"],
    ["Input format", "0-indexed edge list, one \"u v\" per line", "DIMACS .col (1-indexed)", "DIMACS .col from a fixed instance folder"],
    ["Runs per execution", "5 (timing statistics written to CSV)", "1", "1"],
], [27 * mm, 49 * mm, 49 * mm, 49 * mm]))

# ---------------------------------------------------------------- 3. per-implementation
S.append(PageBreak())
S.append(P("3. How each implementation works", h1))

S.append(P("3.1 Hertz (tabucol_hertz.c)", h2))
S.append(P("This is the closest of the three to the original 1987 TabuCol. That paper does "
           "not scan the whole neighbourhood. It generates up to <i>rep</i> random neighbors "
           "and stops at the first one that improves f."))
S.append(Preformatted(
"""repeat until f == 0 or iter == 0:
    C  <- { v : gamma[v][col v] > 0 }                     # O(n) rebuild of conflict_buffer
    best <- +inf ; samples <- r
    while samples > 0:
        do:                                                 # rejection loop
            v <- random element of C ; c <- random color != col v
            f' <- f + gamma[v][c] - gamma[v][col v]
            if f' <= A[f]:  A[f] <- f' - 1 ; break           # aspiration overrides tabu
        while (v,c) in FIFO tabu list                       # O(T) scan
        if f' < best: remember (v,c)
        if f' < f:  samples <- 1                            # stop at first improving sample
        samples--
    f <- best ; push (v*, old color) into FIFO ; col v* <- c*
    for u in N(v*): gamma[u][c*]++ ; gamma[u][old]--
    fprintf(move log)                                       # file I/O inside the timed loop""", code))
S += B([
    "<b>Tabu list.</b> A circular buffer indexed by " + tt("tabu_head % T") + ". Each new "
    "entry overwrites the oldest one, so the tenure is exactly T moves.",
    "<b>Aspiration table.</b> " + tt("int aspiration[n(n−1)/2]") + " is a VLA on the "
    "stack, indexed by the current f. It is checked <i>before</i> the tabu test, so it can "
    "accept non-tabu moves too and end the rejection loop early.",
    "<b>Sampling.</b> Moves are drawn with replacement, so the same move can be sampled more "
    "than once. With small r the search is cheap per iteration but much less greedy than a "
    "full scan, so it usually needs more iterations.",
    "<b>Runs.</b> " + tt("main()") + " runs " + tt("solve()") + " five times. Between runs it "
    "resets γ and the tabu list. The RNG is not reseeded, so each run starts from a different "
    "random coloring. Per-run and aggregate times go to CSV files.",
])

S.append(P("3.2 CoCoThink (TabuCol.cpp)", h2))
S.append(P("A compact version of the Galinier–Hao style TabuCol: best-improvement over the "
           "whole conflicting neighbourhood, with a tenure tied to the objective value."))
S.append(Preformatted(
"""while iter < maxIter:
    iter++
    findMove():                                   # O(n + |C| k)
        for v in 0..n-1 with adjColTab[v][sol v] > 0:
            for c != sol v:
                d <- adjColTab[v][c] - adjColTab[v][sol v]
                if tabuTenure[v][c] < iter : track min d in nontabuMoveList (ties kept)
                else                       : track min d in tabuMoveList
        if f + tabuMin < bestF and tabuMin < nontabuMin : pick random from tabu list
        else                                            : pick random from non-tabu list
    makeMove():                                   # O(deg v)
        sol v <- c ; f += d ; bestF = min(bestF, f)
        tabuTenure[v][old] <- iter + f + rand()%10
        for u in N(v): adjColTab[u][old]-- ; adjColTab[u][c]++
    if f == 0: verify and stop""", code))
S += B([
    "<b>Tie handling.</b> All moves with the minimal Δ are collected in "
    + tt("std::vector") + "s. The lists are cleared whenever a strictly better Δ appears.",
    "<b>Tenure.</b> Uses <i>f</i>, the number of conflicting edges, instead of α·|C|, the "
    "number of conflicting vertices. With many conflicts this gives much longer tenures than "
    "Galinier–Hao (α = 0.6 and |C| ≤ 2f).",
    "<b>Fixed setup.</b> The instance (" + tt("./data/DSJC125.5.col") + "), k = 17 and "
    "10<super>8</super> iterations are hard-coded in " + tt("main.cpp") + ".",
    "<b>Memory.</b> No destructor, so the arrays are never freed. " + tt("UndiGraph")
    + " is copied by value into " + tt("TabuCol") + ", which only copies the pointer to the "
    "adjacency lists.",
])

S.append(P("3.3 gcp_ahead (tabu_col in LocalSearchAlgorithm.cpp)", h2))
S.append(P("Same move-selection logic as CoCoThink. The difference is that it is built on a "
           "general " + tt("Solution") + " class shared by every algorithm in the AHEAD "
           "framework. That class keeps much more state up to date than TabuCol itself needs."))
S.append(Preformatted(
"""greedy_random(solution) ; color_uncolored() ; if use_target: reduce_nb_colors_illegal(k)
outer loop (one pass per k):
    if legal and not use_target: solution <- reduce_nb_colors_illegal(k-1)
    init_deltas()                      # _deltas[c][v] = conflicts[c][v] - conflicts[col v][v]
    tabu_matrix <- n x k zeros ; best_found <- penalty ; turn <- 0
    while time and turn < max_iter and not legal:
        turn++
        for v in 0..n-1 with nb_conflicts(v) > 0:
            for c != col v:
                d <- _deltas[c][v] ; if d > best: continue        # prune before tabu test
                if tabu_matrix[v][c] >= turn and penalty + d >= best_found: continue
                keep min-d moves in best_colorations
        if best_colorations empty: continue                       # turn is wasted, no crash
        (v,c) <- rd::choice(best_colorations)                     # mt19937
        old <- move_to_color(v, c)                                # updates gamma, deltas, C
        tabu_matrix[v][old] <- turn + U[0,10] + floor(0.6 * |C|)
        if penalty < best_found: best_found <- penalty ; best_solution <- solution  # full copy""", code))
S += B([
    "<b>" + tt("move_to_color") + ".</b> Besides the O(deg) γ update, it keeps "
    + tt("_deltas") + " up to date. For every neighbor u that has the old or the new color, "
    "it changes Δ[c][u] and Δ[c][v] for <i>all</i> k colors, which costs O(k) per such "
    "neighbor. It also updates " + tt("_conflicting_vertices") + " with "
    + tt("insert_sorted/erase_sorted") + ": a binary search plus a "
    + tt("vector::insert/erase") + " that shifts O(|C|) elements.",
    "<b>Memory layout.</b> " + tt("_conflicts") + " and " + tt("_deltas") + " are stored "
    "color-major ([c][v]), but the inner scan loops over colors for a fixed v. Every access "
    "therefore jumps to a different row, which is less cache-friendly than the [v][c] layout "
    "Hertz and CoCoThink use.",
    "<b>Copying the best solution.</b> Each new best solution triggers a full copy of the "
    + tt("Solution") + " object, including the k × n tables " + tt("_conflicts") + " and "
    + tt("_deltas") + " (O(nk)). This happens often early in the search and rarely later.",
    "<b>Debug overhead.</b> " + tt("assert(check_solution())") + " runs at least twice per "
    "move and rechecks the whole solution. Timings are only meaningful in a release "
    "(" + tt("NDEBUG") + ") build.",
    "<b>Starting solution and k.</b> " + tt("tabu_col.json") + " sets " + tt('"initialization": "random"')
    + ", which means " + tt("greedy_random") + ". That is <i>not</i> a uniformly random "
    "k-coloring like Hertz and CoCoThink use. Vertices are taken in index order, and each one "
    "gets a random choice among the existing colors with no conflict, plus the option of a "
    "new color. The result is a <i>legal</i> coloring with more than k colors. "
    + tt("reduce_nb_colors_illegal") + " then keeps the k largest color classes and puts "
    "every other vertex on its least-conflicting color. gcp_ahead therefore starts from a "
    "much lower f than a uniform random coloring and has fewer conflicting vertices.",
])

# ---------------------------------------------------------------- 4. tabu & aspiration
S.append(P("4. Tabu mechanism and aspiration in detail", h1))
S.append(table([
    ["", H, CC, G],
    ["Recorded when v moves a → b", "(v, a) appended to the FIFO; the oldest entry is evicted",
     "tabuTenure[v][a] = iter + f + rand()%10", "tabu_matrix[v][a] = turn + U[0,10] + floor(0.6·|C|)"],
    ["Move is tabu if", "(v, c) is in the last T entries", "tabuTenure[v][c] ≥ iter",
     "tabu_matrix[v][c] ≥ turn"],
    ["Effective tenure", "Exactly T moves; independent of the search state",
     "Grows with the number of conflicting edges, plus a random 0–9",
     "Grows with the number of conflicting vertices, plus a random term"],
    ["Aspiration reference", "Per-level table A(f): remembers how good a move from level f was",
     "Global bestF", "best_found for the current k"],
    ["When no move is admissible", "Keeps sampling until it finds one (can loop forever, see §6)",
     "Division by zero (" + tt("rand() % 0") + "), i.e. a crash", "Skips the iteration (" + tt("continue") + ")"],
    ["Tabu-list memory", "2T ints", "nk ints", "nk longs (8 bytes on Linux)"],
], [32 * mm, 47 * mm, 47 * mm, 48 * mm]))
S.append(Spacer(1, 4))
S.append(P("The aspiration rules differ in strength. CoCoThink and gcp_ahead only let a tabu "
           "move through if it would beat the best solution found so far, which is the classic "
           "rule. Hertz's A(z) table is more permissive. It accepts any move that beats what "
           "was previously reached <i>from the same objective level</i>. It also updates "
           "A(f) for non-tabu moves and ends the sampling loop as soon as it fires."))

# ---------------------------------------------------------------- 5. complexity
S.append(P("5. Operation complexity", h1))
S.append(P("Per-iteration cost of each step. s<sub>v</sub> is the number of neighbors of the "
           "moved vertex that have its old or new color (s<sub>v</sub> ≤ deg(v)). "
           "R is the total number of sampled moves, including those rejected as tabu. At most "
           "r of them are accepted."))
S.append(table([
    ["Operation", H, CC, G],
    ["Initialisation (γ, f)", "O(n + m)", "O(n + m)", "O(n + m) γ, plus O(nk) init_deltas and tabu matrix"],
    ["Find conflicting vertices", "O(n), rebuilt every iteration", "O(n) test inside the scan", "O(n) test inside the scan (list kept but not used here)"],
    ["Evaluate one move", "O(1)", "O(1)", "O(1) table lookup"],
    ["Tabu check", "O(T)", "O(1)", "O(1)"],
    ["Neighbourhood exploration", "O(R · T), with R ≈ r or fewer", "O(n + |C|·k)", "O(n + |C|·k)"],
    ["Select move", "O(1), the best sample is tracked", "O(1) + vector pushes for ties", "O(1) + vector pushes for ties"],
    ["Apply move", "O(deg(v))", "O(deg(v))", "O(deg(v) + k·s<sub>v</sub> + |C|)"],
    ["Tabu update", "O(1)", "O(1)", "O(1); |C| is read as a size, not counted"],
    ["Other per-iteration overhead", "One fprintf move-log line (I/O inside the timed loop)", "None",
     "Time check (clock call) every iteration; O(nk) Solution copy and one CSV print (verbose) on each new best"],
    ["<b>Total per iteration</b>", "<b>O(n + R·T + deg)</b>", "<b>O(n + |C|·k + deg)</b>",
     "<b>O(n + |C|·k + deg + k·s<sub>v</sub> + |C|)</b>"],
], [36 * mm, 46 * mm, 44 * mm, 48 * mm]))
S.append(Spacer(1, 6))
S.append(P("Memory", h2))
S.append(table([
    ["Structure", H, CC, G],
    ["Graph", "n² ints (n × n edge_matrix) + n", "O(n + 2m) ints (vector lists)", "O(n + 2m) ints + n² bits (vector&lt;bool&gt; matrix)"],
    ["γ table", "n·k ints, [v][c]", "n·k ints, [v][c]", "k·n ints, [c][v]"],
    ["Δ table", "none", "none", "k·n ints, [c][v]"],
    ["Tabu structure", "2T ints", "n·k ints", "n·k longs"],
    ["Aspiration", "n(n−1)/2 ints on the <b>stack</b>", "2 ints", "1 int"],
    ["Other", "color_array[n] and conflict_buffer[n] (stack VLAs)", "sol[n] + per-iteration move vectors",
     "_colors, _color_size, _conflicting_vertices, best_solution copy (a second set of all of the above)"],
    ["<b>Order</b>", "<b>Θ(n²)</b>", "<b>Θ(n + m + nk)</b>", "<b>Θ(n² bits + m + nk)</b>"],
], [26 * mm, 50 * mm, 46 * mm, 52 * mm]))
S.append(Spacer(1, 5))
S.append(note("<b>Example: DSJC1000.5.</b> Here n = 1000, so the aspiration VLA in Hertz is "
              "499,500 ints ≈ 2 MB on the stack. The default main-thread stack is 1 MB with "
              "MinGW/Windows and 8 MB on Linux. Hertz will therefore probably crash with a "
              "stack overflow at n ≈ 700 or more on Windows unless you link with a larger "
              "stack (e.g. -Wl,--stack,16777216) or move the array to the heap. The n × n "
              "edge_matrix (4 MB for n = 1000) is on the heap and is fine."))

S.append(P("Practical cost comparison", h2))
S += B([
    "<b>Hertz</b> does little work per iteration when r and T are small, but the work is "
    "data-dependent. Each iteration also rebuilds the conflict buffer in O(n), so for large "
    "sparse graphs that O(n) term dominates. The search is less greedy, so it needs more "
    "iterations to reach f = 0. Iteration counts are therefore not comparable across the "
    "three; compare wall-clock time to solution.",
    "<b>CoCoThink</b> is the leanest full-scan version: contiguous [v][c] rows and "
    "nothing kept up to date beyond γ. Its cost per iteration is dominated by |C|·k.",
    "<b>gcp_ahead</b> has the same asymptotic scan cost as CoCoThink, plus extra upkeep in "
    "move_to_color (the k·s<sub>v</sub> Δ update and sorted-vector shifting), "
    "color-major cache access and Solution copies. In a release build, expect each "
    "iteration to be somewhat slower than CoCoThink's for the same n, k and |C|. The "
    "framework's reusable state is what its <i>optimized</i> variant takes advantage of.",
])

# ---------------------------------------------------------------- 6. robustness
S.append(P("6. Correctness and robustness observations", h1))
S.append(table([
    ["Code", "Observation", "Effect"],
    [H, "The inner " + tt("do { … } while (scan_tabu_list(…))") + " loop has no exit if every "
     "move of every conflicting vertex is tabu and none satisfies aspiration.",
     "Infinite loop. Possible when |C|·(k−1) ≤ T, e.g. 2 conflicting vertices, k = 5, T ≥ 8."],
    [H, tt("aspiration[n(n−1)/2]") + " is allocated as a stack VLA inside " + tt("solve()") + ".",
     "Stack overflow on large n (see the note in §5)."],
    [H, tt("fprintf(conflict_file, …)") + " runs on every iteration, between the timing "
     "start and end points.", "Measured times include file I/O. Remove the call or compile it out for benchmarks."],
    [H, tt("while(!feof(f)) fscanf(…)") + " reads the graph without checking the input.",
     "A missing file causes a NULL dereference. A malformed last line can duplicate an edge, "
     "which would double-count that conflict."],
    [H, "Graph rows are " + tt("malloc(n·sizeof(int))") + " and indexed by degree; "
     + tt("rdtsc") + " cycles are measured but never used.", "Wastes memory only; no wrong results."],
    [CC, tt("rand() % nontabuMoveList.size()") + " is called when that list may be empty "
     "(all moves tabu and aspiration fails).", "Integer division by zero, i.e. undefined behaviour or a crash."],
    [CC, "Uses " + tt("rand()") + " without " + tt("srand") + "; the instance and k are hard-coded.",
     "Fully deterministic; changing the experiment means recompiling."],
    [CC, "No destructor; the 2nk ints are never freed.", "Harmless for a single run."],
    [G, "An empty move list skips the iteration with " + tt("continue") + ".",
     "Safe, but the turn is wasted and no tabu entry expires early."],
    [G, "assert(check_solution()) runs on every move.", "Debug builds are much slower; benchmark only with NDEBUG."],
    [G, "The time limit is checked by reading the clock every iteration.", "Small constant overhead; not present in the other two."],
], [22 * mm, 82 * mm, 70 * mm]))

# ---------------------------------------------------------------- 7. FPGA
S.append(P("7. Relevance to the FPGA accelerator", h1))
S += B([
    "<b>Full-scan selection</b> (CoCoThink and gcp_ahead) maps well to hardware. For each "
    "conflicting vertex, all k Δ values can be computed in parallel from one γ row, using k "
    "subtractors and a comparator/arg-min tree. The tabu test is a parallel read of the n × k "
    "tabu matrix. Random tie-breaking can be done with a reservoir-style counter and an LFSR.",
    "<b>Hertz sampling</b> is sequential and data-dependent: rejection loops, an O(T) FIFO "
    "scan and an early exit. In hardware the FIFO scan becomes a small T-entry CAM, which "
    "is cheap, but the variable loop count makes the pipeline harder to schedule.",
    "<b>The γ update</b> is O(deg(v)) read-modify-writes in all three. It is the common "
    "bottleneck, and banking γ by vertex lets several neighbor updates happen per cycle.",
    "<b>gcp_ahead's Δ table and sorted conflict list</b> are software conveniences that "
    "make little sense in hardware. Δ can be produced on the fly from γ, and C fits better "
    "as a bit-vector or an unordered list with swap-remove.",
    "<b>A dynamic tenure</b> (f- or |C|-based) needs a small adder and an LFSR. Unlike a "
    "fixed FIFO tenure, it needs an iteration-stamp matrix (n × k × log<sub>2</sub>I bits) "
    "instead of a T-entry CAM. That is a direct trade-off between on-chip memory and logic.",
])

# ---------------------------------------------------------------- 8. assumptions
S.append(P("8. gcp_ahead configuration (confirmed from parse.cpp)", h1))
S += B([
    "gcp_ahead's parameters come from " + tt("parameters/local_search/tabu_col.json") + ": "
    "α = 0.6, random part in [0, 10] and initialization = random (" + tt("greedy_random") + "). "
    + tt("std::uniform_int_distribution") + " includes both ends, so the random part takes 11 "
    "values (0–10). CoCoThink's " + tt("rand()%10") + " gives 0–9. The JSON has no "
    + tt('"time"') + " entry, so " + tt("get_local_search()") + " in " + tt("parse.cpp")
    + " uses the command-line values: " + tt("-n") + " (default " + tt("LONG_MAX") + " "
    "iterations) and " + tt("-t") + " (default 3600 s).",
    "Confirmed in " + tt("parse.cpp") + ": " + tt('"tabu_col"') + " maps to " + tt("tabu_col()")
    + ", " + tt('"random"') + " maps to " + tt("greedy_random()") + ", and plain local search runs with "
    + tt("verbose = true") + ", so a CSV line is printed on every new best solution. "
    "Complexities are per iteration; a real speed comparison needs timed runs on the same instance and k.",
])

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "TabuCol_Comparison.pdf")
doc = SimpleDocTemplate(out, pagesize=A4, leftMargin=18 * mm, rightMargin=18 * mm,
                        topMargin=14 * mm, bottomMargin=15 * mm,
                        title="TabuCol implementations: comparison",
                        author="Meliksah Caliskan")
doc.build(S, onFirstPage=footer, onLaterPages=footer)
print(out)
