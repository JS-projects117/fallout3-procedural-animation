"""Summarize onset capture without using screen recordings."""
import argparse,json,math
from pathlib import Path
from collections import defaultdict,Counter

def local_feet(row,key):
 yaw=row.get("helperYaw",0) if key=="helperFeet" else row.get("yaw",0)
 c,s=math.cos(yaw),math.sin(yaw)
 return [[c*p[0]+s*p[2],p[1],-s*p[0]+c*p[2]] for p in row[key]]

def analyze(path):
 groups=defaultdict(list);bad=0
 for line in Path(path).read_text().splitlines():
  try:r=json.loads(line);groups[r["episode"]].append(r)
  except (ValueError,KeyError):bad+=1
 result=[]
 for episode,rows in groups.items():
  first=rows[0];item={"episode":episode,"samples":len(rows),"span_ms":rows[-1]["tick"]-first["tick"],"peak_speed_mps":max(r["speed"] for r in rows),"sources":dict(Counter(r["source"] for r in rows)),"reasons":dict(Counter(r["reason"] for r in rows)),"max_helper_age_ms":max(r["ageMs"] for r in rows),"helper_sequences":len(set(r["received"] for r in rows))}
  for key in ("nativeFeet","helperFeet","finalFeet"):
   base=local_feet(first,key);latency=None;peak=0
   for row in rows:
    feet=local_feet(row,key);distance=max(math.dist(base[k],feet[k]) for k in range(2));peak=max(peak,distance)
    if latency is None and distance>=.05:latency=row["tick"]-first["tick"]
   item[key]={"first_5cm_ms_from_first_sample":latency,"peak_excursion_m":peak}
  result.append(item)
 return {"episodes":result,"malformed_lines":bad,"limitation":"Times start at first captured movement sample, not keypress. Excursion flags possible stalls; it does not establish visual quality."}

if __name__=="__main__":
 p=argparse.ArgumentParser(description=__doc__);p.add_argument("log",type=Path);p.add_argument("--output",type=Path);a=p.parse_args();report=analyze(a.log);text=json.dumps(report,indent=2)
 if a.output:a.output.write_text(text)
 print(text)
