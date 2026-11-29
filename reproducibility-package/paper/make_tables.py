#!/usr/bin/env python3
"""Generate paper/generated_tables.tex from the recorded results:
   ../sims/explorer/results/validation.txt, embedded.txt and
   ../sims/emulator/results/emu_*.txt. Do not edit the generated file."""
from pathlib import Path
from zipfile import ZipFile, Path as ZipPath
import re

here = Path(__file__).resolve().parent
# In S1 this script lives in paper/. The outer manuscript ships S1 as a ZIP.
root = here.parent
archive = None
if (here / "EDG_submission_v2.zip").is_file():
    archive = ZipFile(here / "EDG_submission_v2.zip")
    root = ZipPath(archive, at="EDG_submission_v2/")
res = root / "sims" / "explorer" / "results"
emu = root / "sims" / "emulator" / "results"
sample = root / "samples" / "03-grouped-offers"

LINE = re.compile(r"^(\S+)\s+(\S+)\s+states=(\d+).*?stalls=(\d+)\s+markings=(\d+)/(\d+)")


def parse(path):
    rows, last = {}, None
    for line in path.read_text().splitlines():
        m = LINE.match(line)
        if m:
            net, design = m[1], m[2]
            last = (net, design)
            rows[last] = dict(states=int(m[3]), stalls=int(m[4]), marks=int(m[5]),
                              total=int(m[6]), complete=True)
        elif "INCOMPLETE" in line and last:
            rows[last]["complete"] = False
    return rows


def fmt(n):
    return f"{n:,}"


def cov(r):
    # a capped search that reached every reference marking still has exact coverage
    lower = not r["complete"] and r["marks"] < r["total"]
    return (r"$\geq$" if lower else "") + str(r["marks"])


def stall(r):
    return str(r["stalls"]) + ("" if r["complete"] else r"$^{+}$")


CLASS = {"fork-join": "MG", "buffer-2": "MG", "choice-merge": "FC", "kitting": "FC",
         "mutex": "S1", "mutex-idle": "S1", "sensor-choice": "S1", "sensor-choice-2": "S1",
         "philosophers-2": "S2", "philosophers-3": "S2", "efc-pair": "S2",
         "job-shop": "S1", "job-shop-rev": "S1", "level-crossing": "MG", "car-park": "S2"}
NAME = {"choice-merge": "choice--merge", "fork-join": "fork--join",
        "job-shop": r"job shop ($m_2$: job 1)", "job-shop-rev": r"job shop ($m_2$: job 2)",
        "level-crossing": "level crossing", "car-park": "parking scenario"}
SIZE = {"fork-join": "5/4", "buffer-2": "6/4", "choice-merge": "4/5", "kitting": "4/4",
        "mutex": "7/6", "mutex-idle": "7/6", "philosophers-2": "6/4", "philosophers-3": "9/6",
        "efc-pair": "2/2", "sensor-choice": "7/6", "sensor-choice-2": "7/6",
        "job-shop": "8/6", "job-shop-rev": "8/6", "level-crossing": "12/7", "car-park": "14/12"}
D = ["offer", "offer*", "release", "release*"]

val = parse(res / "validation.txt")
order = ["fork-join", "buffer-2", "choice-merge", "kitting", "mutex", "mutex-idle",
         "sensor-choice", "sensor-choice-2", "philosophers-2", "philosophers-3", "efc-pair"]
rows = []
for n in order:
    r = [val[(n, d)] for d in D]
    rows.append(f"{NAME.get(n, n)} & {CLASS[n]} & {SIZE[n]} & {r[0]['total']} & "
                f"{fmt(r[2]['states'])} ({'C' if r[2]['complete'] else 'T'}) & "
                + " & ".join(cov(x) for x in r) + " & "
                + " & ".join(stall(x) for x in r) + r"\\")
validation = "\n".join(rows)

emb = parse(res / "embedded.txt")


def emu_summary(model):
    t = (emu / f"emu_{model}.txt").read_text()
    g = lambda k: re.search(k, t)
    fires = int(g(r"firings\s+: (\d+)")[1])
    rel, req = g(r"releases / requests : (\d+) / (\d+)").groups()
    marks = g(r"distinct markings\s+: (\d+)")[1]
    tasks = g(r"tasks / free heap\s+: (\d+)")[1]
    end = "dead" if "dead marking" in t else ("stall" if "STALL" in t else "running")
    return tasks, fmt(fires), f"{rel}/{req}", marks, end


rows = []
for n, model in [("job-shop", "jobshop"), ("job-shop-rev", "jobshop_rev"),
                 ("level-crossing", "levelcrossing"), ("car-park", "parking")]:
    r = [emb[(n, d)] for d in D]
    tasks, fires, rr, marks, end = emu_summary(model)
    rows.append(f"{NAME[n]} & {SIZE[n]} & {CLASS[n]} & "
                f"{fmt(r[2]['states'])}{'' if r[2]['complete'] else '$^{+}$'} & "
                f"{cov(r[0])}/{cov(r[2])}/{r[2]['total']} & {stall(r[0])}/{stall(r[1])}/{stall(r[2])}/{stall(r[3])} & "
                f"{tasks} & {fires} & {rr} & {marks}/{r[2]['total']} & {end}\\\\")
tasks, fires, rr, marks, end = emu_summary("sensorchoice")
_, fires1, _, marks1, end1 = emu_summary("sensorchoice_v1")
embedded = "\n".join(rows)


# A successful run checks each grant and terminal marking. Each printed search
# row appears only after its worklist is exhausted and all assertions pass.
search_names = {
    "A=PQ, B=PQ": "Shared pair",
    "A=PQ, B=PQ, two tokens each": "Two shared pairs",
    "A=PQ, B=PR, Q empty": "Unequal presets",
    "A=P, B=PQ, C=Q": "Three competing presets",
}
search = []
for line in (sample / "handshake_results.txt").read_text().splitlines():
    name, counts = line.split(": ", 1)
    match = re.match(r"(\d+) states, (\d+) terminal states,", counts)
    search.append(f"{search_names.pop(name)} & {int(match[1]):,} & {match[2]} & 0 & 0" + r"\\")
if search_names:
    raise ValueError(f"Missing grouped search rows: {search_names}")
group_counts = re.search(r"Two pairs, 256 seeds: A=(\d+) B=(\d+) max intervening grants before service=(\d+)",
                         (sample / "host_checks.txt").read_text())
grouped = "\\newcommand{\\GroupedSearchRows}{%\n" + "\n".join(search) + "}\n"
for key, value in zip(["A", "B", "Wait"], group_counts.groups()):
    grouped += "\\newcommand{\\Grouped" + key + "}{" + value + "}\n"
out = here / "generated_tables.tex"
out.write_text(
    "% Generated by paper/make_tables.py from sims/*/results -- do not edit.\n"
    "\\newcommand{\\ValidationRows}{%\n" + validation + "}\n"
    "\\newcommand{\\EmbeddedRows}{%\n" + embedded + "}\n"
    f"\\newcommand{{\\SensorFirings}}{{{fires}}}\n"
    f"\\newcommand{{\\SensorRelReq}}{{{rr}}}\n"
    f"\\newcommand{{\\SensorVOneFirings}}{{{fires1}}}\n" + grouped)
print("wrote", out)

if archive is not None:
    archive.close()
