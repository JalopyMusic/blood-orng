"""Report host footprint and newly visible WebKit resident sizes separately."""
import subprocess
import sys

def webkit():
    rows = subprocess.check_output(["ps","-axo","pid=,rss=,comm="],text=True).splitlines()
    answer = {}
    for row in rows:
        fields = row.split(maxsplit=2)
        if len(fields)==3 and fields[2].rsplit("/",1)[-1].startswith("com.apple.WebKit."):
            answer[int(fields[0])] = int(fields[1])
    return answer

before = webkit()
with subprocess.Popen(sys.argv[1:],stdout=subprocess.PIPE,text=True) as process:
    for line in process.stdout:
        print(line.rstrip())
        if line.startswith(("open 1 ","open 8 ","open 20 ","open 32 ","closed")):
            now=webkit()
            new=now.keys()-before.keys()
            print(len(new),"new WebKit processes, %.1f MiB summed RSS"%(sum(now[pid] for pid in new)/1024))
sys.exit(process.returncode)
