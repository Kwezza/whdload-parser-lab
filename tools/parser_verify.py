"""Independent XML oracle and repeatable parser fixtures; no catalogue authoring."""
from pathlib import Path
import csv
import hashlib
import io
import json
import random
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
BASE = ROOT / "assets/defs"
FIXTURES = ROOT / "build/parser-fixtures"
PACKS = [("Games", "Game(2026-04-17).dat",3973),("Demos","Demo(2026-03-23).dat",904),
         ("Magazines","Mags(2025-07-24).dat",104),("GamesBeta","GamB(2026-04-26).dat",128),
         ("DemosBeta","DemB(2026-04-20).dat",12)]


def table(path):
    with path.open(encoding="utf-8",newline="") as f:
        return list(csv.reader(f))


def write(path, rows):
    with path.open("w",encoding="utf-8",newline="") as f:
        csv.writer(f,lineterminator="\n").writerows(rows)


def copy_set(name):
    folder=FIXTURES/name
    folder.mkdir(parents=True,exist_ok=True)
    for path in BASE.glob("*.csv"):
        shutil.copyfile(path,folder/path.name)
    return folder


def prepare():
    FIXTURES.mkdir(parents=True,exist_ok=True)
    missing=copy_set("missing-ignore")
    if (missing/"ignore_tokens.csv").exists():
        (missing/"ignore_tokens.csv").unlink()
    shuffled=copy_set("shuffled")
    rng=random.Random(34)
    for path in shuffled.glob("*.csv"):
        rows=table(path);body=rows[1:];rng.shuffle(body);write(path,[rows[0],*body])
    mutations={"bad-id":("Chipset.csv",lambda rows: rows[1].__setitem__(0,"0")),
               "bad-reference":("Rules.csv",lambda rows: rows[1].__setitem__(4,"65535")),
               "bad-duplicate":("Rules.csv",lambda rows: rows[2].__setitem__(0,rows[1][0])),
               "bad-language":("Language.csv",lambda rows: rows[1].__setitem__(0,"17")),
               "bad-platform":("Platform.csv",lambda rows: rows[1].__setitem__(4,"2")),
               "bad-override":("metadata_overrides.csv",lambda rows: rows[1].__setitem__(5,"")),
               "bad-ignore":("ignore_tokens.csv",lambda rows: rows.append(["Games","A__B","invalid empty span"])),
               "bad-title":("name_overrides.csv",lambda rows: rows.append([rows[1][0],"conflicting replacement"]))}
    for name,(filename,change) in mutations.items():
        folder=copy_set(name);rows=table(folder/filename);change(rows);write(folder/filename,rows)
    bonus=copy_set("custom-pack")
    rows=table(bonus/"Packs.csv");rows.append(["6","Bonus","*","1"]);write(bonus/"Packs.csv",rows)
    (FIXTURES/"Bonus.dat").write_text('<datafile><header><name>Commodore Amiga - WHDLoad - Bonus</name><version>fixture</version></header><rom name="Game_v1.0_AGA.lha" size="1" crc="00000000"/></datafile>',encoding="utf-8")
    texts={"csv-valid.csv":'First,Second,Third\r\n"comma,value","a""quote",  spaced  \r\n"line\nbreak",two,three\none,two,three',
           "csv-quote.csv":'a"b,c\n',"csv-close.csv":'"a"X,b\n',"csv-unterminated.csv":'a,"b',
           "csv-columns.csv":','.join(['x']*17)+'\n',"csv-limit.csv":'x'*4096+'\n',
           "dat-valid.dat":'<datafile><!-- > <rom name="False.lha" size="1"/> quote " -->'
             '<rom name="A&amp;B_v1.0.lzx" size="4294967295" crc="00000000"/>'
             '<rom name="Literal&amp;amp;Title.lha" size="0"/>'
             '<rom name="Num&#38;Title.lha" size="1" crc="bad"/></datafile>',
           "dat-entity.dat":'<datafile><rom name="A&unknown;.lha" size="1"/></datafile>',
           "dat-duplicate.dat":'<datafile><rom name="A.lha" name="B.lha" size="1"/></datafile>',
           "dat-overflow.dat":'<datafile><rom name="A.lha" size="4294967296"/></datafile>',
           "dat-truncated.dat":'<datafile><rom name="A.lha',"dat-root.dat":'<rom name="A.lha" size="1"/>',
           "dat-spacing.dat":'<datafile><rom name="A.lha"size="1"/></datafile>'}
    for name,text in texts.items():
        (FIXTURES/name).write_bytes(text.encode("utf-8"))
    return FIXTURES


def execute(args, expected=0):
    r=subprocess.run([str(a) for a in args],cwd=ROOT,capture_output=True,text=True)
    if r.returncode!=expected:
        raise RuntimeError(f"{args}: exit {r.returncode}, expected {expected}\n{r.stdout}{r.stderr}")
    return r.stdout+r.stderr


def verify_records(path, dat):
    with path.open(encoding="utf-8",newline="") as f:
        records=list(csv.DictReader(f))
    oracle=list(ET.parse(dat).iter("rom"))
    if len(records)!=len(oracle):
        raise RuntimeError(f"record count differs: {path}")
    for row,source in zip(records,oracle):
        a=source.attrib
        if row["Archive"]!=a["name"] or int(row["Bytes"])!=int(a["size"]) or int(row["CRC32"],16)!=int(a["crc"],16):
            raise RuntimeError(f"exact archive/size/CRC mismatch: {a['name']}")
        if row["CRCPresent"]!="1" or row["CRCValid"]!="1":
            raise RuntimeError(f"CRC presence lost: {a['name']}")
    return {"archives":len(records),"raw_groups":len({r["RawKey"] for r in records}),
            "overrides":sum(int(r["Override"])!=0 for r in records),
            "sha256":hashlib.sha256(path.read_bytes()).hexdigest()}


def run_tests(binary,audit,mode):
    folder=ROOT/"build/parser-runtime"/mode;folder.mkdir(parents=True,exist_ok=True)
    output=execute([Path(binary).resolve(),BASE,FIXTURES,folder])
    for i in range(1,35):
        if f"T{i:02d} PASS" not in output:
            raise RuntimeError(f"missing parser regression T{i:02d}: {output}")
    if "0 failures" not in output:
        raise RuntimeError(output)
    second=execute([Path(binary).resolve(),FIXTURES/"shuffled",FIXTURES,folder])
    def fingerprint(text):
        return next(line for line in text.splitlines() if line.startswith("parser fingerprint="))
    if fingerprint(output)!=fingerprint(second):
        raise RuntimeError("CSV row order changed classification")
    print(next(line for line in output.splitlines() if line.startswith("parser tests:")))
    evidence={"regressions":output,"shuffled":fingerprint(second),"packs":{}}
    for pack,filename,count in PACKS:
        prefix=folder/pack;dat=ROOT/"assets/dats"/filename
        text=execute([Path(audit).resolve(),BASE,pack,dat,prefix,"--quiet"])
        expected=verify_records(prefix.with_suffix(".records.csv"),dat)
        if expected["archives"]!=count or "rejected=0" not in text:
            raise RuntimeError(f"rejected/missing reference archives: {text}")
        expected["summary"]=text;evidence["packs"][pack]=expected
        if mode=="release":
            shuffled=folder/(pack+"-shuffled")
            execute([Path(audit).resolve(),FIXTURES/"shuffled",pack,dat,shuffled,"--quiet"])
            for suffix in (".records.csv",".unmatched.csv"):
                if prefix.with_suffix(suffix).read_bytes()!=shuffled.with_suffix(suffix).read_bytes():
                    raise RuntimeError("CSV row reordering changed all-DAT classifications/review counts")

        if mode!="release":
            reference=ROOT/"build/parser-runtime/release"/f"{pack}.records.csv"
            if reference.read_bytes()!=prefix.with_suffix(".records.csv").read_bytes():
                raise RuntimeError("memory mode changed parsed records")
    for args in (["--quiet"],["--quiet","--cancel-after=0"],["--quiet","--cancel-after=3"]):
        is_cancel=any(a.startswith("--cancel") for a in args)
        prefix=folder/("cancel"+str(len(args))+args[-1].split('=')[-1])
        execute([Path(audit).resolve(),BASE,"Games",ROOT/"assets/dats/Game(2026-04-17).dat",prefix,*args],10 if is_cancel else 0)
    execute([Path(audit).resolve(),BASE,"Demos",ROOT/"assets/dats/Game(2026-04-17).dat",folder/"wrong-pack","--quiet"],20)
    execute([Path(audit).resolve(),FIXTURES/"custom-pack","Bonus",FIXTURES/"Bonus.dat",folder/"Bonus","--quiet"])
    print(f"PASS parser {mode}: T01-T34, shuffled CSVs, five DATs/5121 exact names/sizes/CRCs, cancellation and custom pack")
    return evidence


if __name__=="__main__":
    if len(sys.argv)>1 and sys.argv[1]=="prepare":
        prepare()
    else:
        prepare();run_tests(*sys.argv[1:])
