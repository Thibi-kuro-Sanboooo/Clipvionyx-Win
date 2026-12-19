"""Package a pinned Clipvionyx Git tree, using its fixed official SQLite dependency and the previous release file inventory."""
import argparse, hashlib, os, pathlib, re, subprocess, tempfile, zipfile
from pathlib import Path, PurePosixPath
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

def sha(data): return hashlib.sha256(data).hexdigest()
def git(*args): return subprocess.check_output(["git", *args])
def safe(path):
    p=PurePosixPath(path)
    if (not path or path.startswith("/") or chr(92) in path or ":" in path or
        ".." in p.parts or "." in path.split("/") or str(p)!=path or any(ord(c)<32 for c in path)):
        raise ValueError("unsafe member: "+repr(path))
def write(path, root, files):
    with ZipFile(path,"x",ZIP_DEFLATED) as z:
        for name, data in [("",b"")]+sorted(files.items()):
            i=ZipInfo(root+"/"+name,(2026,12,19,0,0,0));i.compress_type=ZIP_DEFLATED
            i.create_system=3;i.external_attr=((0o40755 if not name else 0o100644)<<16) | (16 if not name else 0)
            z.writestr(i,data)
    with ZipFile(path) as z:
        names=z.namelist()
        if len(set(n.casefold() for n in names))!=len(names) or z.testzip() is not None:raise ValueError("bad CRC or duplicate")
        if set(names)!={root+"/"}|{root+"/"+p for p in files}:raise ValueError("bad root/member set")
        for n,v in files.items():
            safe(n)
            if z.read(root+"/"+n)!=v:raise ValueError("member bytes: "+n)
def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--commit",required=True);ap.add_argument("--sqlite",type=Path,required=True)
    ap.add_argument("--out",type=Path,required=True);a=ap.parse_args()
    src=git("rev-parse","--verify",a.commit+"^{commit}").decode().strip()
    tree=git("rev-parse",src+"^{tree}").decode().strip();files={}
    for rec in git("ls-tree","-r","-z",src).split(bytes(1)):
        if not rec: continue
        meta, raw=rec.split(b"\t",1); mode,typ,blob=meta.decode().split();name=raw.decode()
        safe(name)
        if typ!="blob" or mode not in ("100644","100755"):raise ValueError("nonregular "+name)
        files[name]=git("cat-file","blob",blob)
    if len(files)!=len(set(x.casefold() for x in files)) or "BUILD.bat" not in files:raise ValueError("tree check")
    prefix="Clipvionyx-v0.14.0-Preview"
    if prefix.encode() not in files["BUILD.bat"]:raise ValueError("version mismatch")
    oldsrc="5f6b1bcc7b72c033c5129fb705a164c0ce651436"
    required=set(git("ls-tree","-r","-z","--name-only",oldsrc).decode().split(chr(0))[:-1])
    required.update({"vendor/sqlite.zip","SHA256SUMS.txt","SOURCE-TREE.txt"})
    rawvendor=a.sqlite.read_bytes()
    if sha(rawvendor)!="c3408626159420e3096ff78825648787eb92e3e1250ecbae1ea096cfeb1fd782":raise ValueError("SQLite mismatch")
    a.out.mkdir(parents=True,exist_ok=True)
    published=[a.out/(prefix+"-"+k+".zip") for k in ("Source","BuildKit")]+[a.out/(prefix+"-SHA256SUMS.txt")]
    if any(x.exists() for x in published):raise FileExistsError("no overwrites")
    with tempfile.TemporaryDirectory(dir=a.out) as tmp:
        temp=Path(tmp);sums=[]
        for kind in ("Source","BuildKit"):
            member=files.copy()
            if kind=="BuildKit":
                member["BUILD.bat"]=files["BUILD.bat"].replace(b"\r\n",b"\n").replace(b"\n",b"\r\n")
                member["vendor/sqlite.zip"]=rawvendor
            fmt=" (BUILD.bat CRLF)" if kind=="BuildKit" else " (Git bytes)"
            member["SOURCE-TREE.txt"]=f"Source commit: {src}\nGit tree: {tree}\nFiles from tree: {len(files)}{fmt}\n".encode()
            member["SHA256SUMS.txt"]="".join(f"{sha(data)}  {n}\n" for n,data in sorted(member.items())).encode()
            if kind=="BuildKit" and required-set(member):raise ValueError("dropped previous kit paths: "+str(required-set(member)))
            root=prefix+"-"+kind;fn=root+".zip";path=temp/fn;write(path,root,member)
            sums.append(f"{sha(path.read_bytes())}  {fn}\n")
            print(kind,len(member),"files",path.stat().st_size,"bytes",sums[-1].strip())
        (temp/published[-1].name).write_bytes("".join(sorted(sums,key=lambda x:x.split("  ")[1])).encode())
        for dest in published:
            os.link(temp/dest.name,dest)
    print("source",src,"tree",tree,"old layout contained",len(required),"members")
if __name__=="__main__":main()
