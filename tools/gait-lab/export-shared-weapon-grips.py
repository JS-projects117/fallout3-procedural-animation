from pathlib import Path
import subprocess,sys
root=Path.cwd();private=root/'out/weapon-research/private-geometry';base=private/'native-family-fixtures-v2'
profiles=[(6,4,'2haaimis','rifle-motion'),(5,0,'2hraimis','rifle-motion'),(3,0,'1hpaimis','pistol-motion'),(3,4,'1hpaimis','revolver-speedloader-motion'),(3,10,'1hpaimis','revolver-speedloader-motion'),(4,5,'laser-pistol-aimis-neutral.json','pistol-motion'),(4,7,'plasma-pistol-aimis-neutral.json','pistol-motion'),(4,8,'1hpaimis','pistol-motion'),(4,9,'1hpaimis','pistol-motion'),(5,3,'2hraimis','rifle-motion'),(6,0,'2haaimis','rifle-motion'),(6,1,'2haaimis','energy-rifle-motion'),(6,2,'2haaimis','sniper-motion'),(7,1,'2hraimis','energy-rifle-motion'),(8,2,'2hhaim','heavy-motion'),(8,4,'2hhaim','heavy-leftload-motion'),(9,0,'2hlaim','heavy-motion'),(9,4,'2hlaim','heavy-motion')]
for kind,reload,fixture,bank in profiles:
 fixture=private/fixture if fixture.endswith('.json') else base/f'native-{fixture}-nonaccum.json'
 subprocess.run([sys.executable,'tools/gait-lab/replay-weapon-overlay.py',str(fixture),str(root/f'out/weapon-research/{bank}.bin'),str(kind),str(reload),'--export-grip',str(root/f'out/weapon-research/grip-family-{kind}-{reload}.txt'),'--export-grip-only'],check=True)
