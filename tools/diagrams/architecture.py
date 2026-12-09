# Draws docs/architecture.svg. Usage: python3 tools/diagrams/architecture.py docs/architecture.svg
#   then: rsvg-convert -z 2 docs/architecture.svg -o docs/architecture.png
import sys
W, H = 1400, 1165
out = []
A = out.append
INK, SUB, LINE, ACC = "#1d232b", "#5b6470", "#9aa3ad", "#b3262d"
SANS = "Noto Sans, DejaVu Sans, sans-serif"
MONO = "DejaVu Sans Mono, monospace"
def esc(s): return s.replace("&","&amp;").replace("<","&lt;").replace(">","&gt;")
def band(y, h, fill, stroke, name, path):
    A(f'<rect x="30" y="{y}" width="{W-60}" height="{h}" rx="14" fill="{fill}" stroke="{stroke}"/>')
    A(f'<text x="54" y="{y+30}" font-family="{SANS}" font-size="15" font-weight="700" letter-spacing="1.5" fill="{ACC}">{name}</text>')
    A(f'<text x="{54+len(name)*10.9+(len(name)-1)*1.5+16}" y="{y+30}" font-family="{MONO}" font-size="13" fill="{SUB}">{esc(path)}</text>')
def box(x, y, w, h, title, lines=(), mono_title=False, accent=False):
    A(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="8" fill="#ffffff" stroke="{ACC if accent else "#c3c9d1"}" stroke-width="{1.6 if accent else 1.2}"/>')
    n = 1 + len(lines)
    top = y + h/2 - (n-1)*10 + 5
    ff = MONO if mono_title else SANS
    A(f'<text x="{x+w/2}" y="{top}" text-anchor="middle" font-family="{ff}" font-size="15" font-weight="700" fill="{INK}">{esc(title)}</text>')
    for i, l in enumerate(lines):
        A(f'<text x="{x+w/2}" y="{top+21+i*19}" text-anchor="middle" font-family="{SANS}" font-size="12.5" fill="{SUB}">{esc(l)}</text>')
def group(x, y, w, h, title, sub, items):
    A(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="8" fill="#ffffff" stroke="#c3c9d1" stroke-width="1.2"/>')
    A(f'<text x="{x+16}" y="{y+26}" font-family="{SANS}" font-size="15" font-weight="700" fill="{INK}">{esc(title)}</text>')
    A(f'<text x="{x+16}" y="{y+45}" font-family="{SANS}" font-size="12" fill="{SUB}">{esc(sub)}</text>')
    cy = y + 62
    for kind, a, b in items:
        if kind == "sep":
            A(f'<line x1="{x+12}" y1="{cy+4}" x2="{x+w-12}" y2="{cy+4}" stroke="#dde1e6" stroke-dasharray="4 3"/>'); cy += 14; continue
        A(f'<rect x="{x+12}" y="{cy}" width="{w-24}" height="38" rx="6" fill="#f5f6f8" stroke="#e1e4e8"/>')
        A(f'<text x="{x+24}" y="{cy+16}" font-family="{MONO}" font-size="13" font-weight="700" fill="{INK}">{esc(a)}</text>')
        A(f'<text x="{x+24}" y="{cy+31}" font-family="{SANS}" font-size="11.5" fill="{SUB}">{esc(b)}</text>')
        cy += 46
def arrow(pts, label=None, lx=None, ly=None, dashed=False, anchor="start", both=False):
    d = "M" + " L".join(f"{x},{y}" for x, y in pts)
    A(f'<path d="{d}" fill="none" stroke="#4a525c" stroke-width="1.5" {"stroke-dasharray=\"5 4\"" if dashed else ""} marker-end="url(#ah)"{" marker-start=\"url(#ah)\"" if both else ""}/>')
    if label:
        A(f'<text x="{lx}" y="{ly}" text-anchor="{anchor}" font-family="{SANS}" font-size="12" font-style="italic" fill="#3d4550" paint-order="stroke" stroke="#ffffff" stroke-width="4">{esc(label)}</text>')

A(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">')
A('<defs><marker id="ah" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto-start-reverse"><path d="M0,0 L10,5 L0,10 z" fill="#4a525c"/></marker></defs>')
A(f'<rect width="{W}" height="{H}" fill="#ffffff"/>')
A(f'<text x="30" y="40" font-family="{SANS}" font-size="22" font-weight="700" fill="{INK}">sssp-lab architecture</text>')
A(f'<text x="290" y="40" font-family="{SANS}" font-size="14" fill="{SUB}">static UI  ·  C++20 REST backend (namespace sp), layers depend only downward</text>')

# Frontend
band(60, 170, "#f7f7f9", "#d9dce1", "FRONTEND", "frontend/ · ES modules, no build step")
box(80, 110, 230, 90, "api.js", ["fetch wrapper", "error JSON → ApiError"], mono_title=True, accent=True)
box(350, 110, 300, 90, "Visualize view", ["graph-canvas.js (Cytoscape) · graph-model.js", "trace.js · duan-trace.js replay the trace"])
box(690, 110, 300, 90, "Benchmark view", ["one request per sweep point", "SVG chart · verdict · CSV / JSON export"])
box(1030, 110, 290, 90, "main.js", ["routing #/visualize · #/benchmark", "theme switch · backend health polling"], mono_title=True)
arrow([(350,155),(310,155)])
arrow([(690,185),(670,185),(670,212),(195,212),(195,200)])

# API
band(270, 230, "#fbf3f3", "#ecd3d4", "API", "api/")
box(80, 320, 170, 80, "ApiServer", ["cpp-httplib · CORS", "exceptions → 400 / 500"])
box(310, 320, 140, 80, "Router", ["(method, path)", "→ action"])
box(490, 320, 300, 80, "Controllers", ["Algorithm · Graph", "Simulation · Benchmark"])
box(830, 320, 230, 80, "Request DTOs", ["XxxDto::fromJson", "shape and types (JsonReader)"])
box(1100, 320, 220, 80, "RequestValidator", ["ids, ranges, size Limits", "ValidationError → 400 + field"])
box(80, 420, 370, 60, "Responses", ["results → JSON · ∞ and −1 → null"])
for x1, x2 in [(250,310),(450,490),(790,830),(1060,1100)]:
    arrow([(x1,360),(x2,360)])
arrow([(165,200),(165,320)], "JSON over HTTP  ·  /api/*", 177, 256, both=True)
arrow([(520,400),(520,450),(450,450)])
arrow([(165,420),(165,400)])

# Application
band(520, 270, "#f2f5fa", "#d3dbe8", "APPLICATION", "application/ · use cases")
box(80, 600, 260, 90, "AlgorithmCatalog", ["ids and supported", "algorithm × queue pairs", "(read by validator, /algorithms)"])
box(380, 600, 280, 90, "SimulationService", ["runs to completion, stateless", "→ full step trace + distances"])
box(700, 600, 320, 90, "BenchmarkService", ["mutex-serialized · CpuTopology", "pinned workers, warm-up + latch", "runFast() timings, matchesReference"])
box(1060, 600, 260, 90, "GraphGenerator", ["random · grid · complete", "deterministic by seed"])
box(380, 720, 640, 52, "AlgorithmFactory", ["runtime enums → template instantiations"])
arrow([(600,400),(600,600)], "config / result", 610, 560, both=True)
arrow([(760,400),(760,600)], "config / result", 770, 560, both=True)
arrow([(1020,645),(1060,645)])
arrow([(480,690),(480,720)], "createTraced()", 490, 710)
arrow([(860,690),(860,720)], "create()", 870, 710)

# Domain
band(810, 330, "#f3f8f3", "#d3e3d4", "DOMAIN", "domain/ · no I/O")
group(80, 870, 380, 250, "Algorithms", "IAlgorithm (virtual) over templates", [
    ("i","Dijkstra<Q, Sink>","step() for traces · runFast() for benchmarks"),
    ("i","Duan<Q>","BMSSP, fast · FindPivots + BatchQueue"),
    ("i","SteppedDuan<Q, Sink>","readable twin · emits DuanCommand"),
    ("i","DuanParameters","k, t (defaults from log n)")])
group(500, 870, 330, 250, "Priority queues", "PriorityQueue concept · Q of the variant", [
    ("i","CustomBinaryHeap","our own binary heap"),
    ("i","BoostBinaryHeap","boost::heap::d_ary_heap, arity 2"),
    ("i","BoostFibonacciHeap","boost::heap::fibonacci_heap"),
    ("i","BatchQueue","Duan's D, not swappable")])
group(870, 870, 250, 250, "Commands", "step events and sinks", [
    ("i","DijkstraCommand","extract · relax · settle …"),
    ("i","DuanCommand","call · pivots · pull · complete …"),
    ("i","VectorCommandSink","records into a Trace"),
    ("i","NullCommandSink","enabled = false, compiled away")])
group(1160, 870, 160, 250, "Graph", "adjacency → CSR", [
    ("i","add_edge","w ≥ 0, finite"),
    ("i","finalize()","pack to CSR"),
    ("i","neighbors()","inline span")])
arrow([(420,772),(420,870)], "instantiates", 430, 834)
arrow([(640,772),(640,870)])
arrow([(960,772),(960,870)])
arrow([(1240,690),(1240,870)], "builds", 1250, 834)

A('</svg>')
open(sys.argv[1], "w").write("\n".join(out))
