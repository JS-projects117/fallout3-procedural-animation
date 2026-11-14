import {defaultConfig} from './vendor/locomotion/index.ts';

export const armControls=[
 ['armSwing','Upper-arm swing',0,70,1,'deg','Walking swing at the shoulder.'],
 ['armForward','Upper-arm forward / back',-40,50,1,'deg','Centre of the swing; forearms follow this angle.'],
 ['armAbduction','Upper-arm outward angle',0,45,1,'deg','How far upper arms hang away from the torso.'],
 ['shoulderSwing','Clavicle follow-through',0,1,.05,'factor','Shoulder movement accompanying the arm swing.'],
 ['shoulderDrop','Shoulder drop',0,20,1,'deg','Relaxed downward angle of the clavicles.'],
 ['armSwingFrequency','Upper-arm response',.5,8,.1,'Hz','Higher values follow the swing sooner.'],
 ['elbowBend','Forearm resting bend',0,120,1,'deg','Elbow flexion relative to the upper arm.'],
 ['elbowSwingBend','Forearm extra swing bend',0,70,1,'deg','Additional bend as the arm swings forward.'],
 ['forearmFrequency','Forearm follow speed',.5,10,.1,'Hz','Higher values follow the upper arm sooner; lower values add lag.'],
 ['handFrequency','Wrist follow speed',.5,10,.1,'Hz','How quickly the hand follows the forearm.'],
 ['runArmSwing','Running upper-arm swing',0,90,1,'deg','Upper-arm swing when running.'],
 ['runArmAbduction','Running outward angle',0,45,1,'deg','Upper-arm spread when running.'],
 ['runElbowBend','Running forearm bend',0,130,1,'deg','Elbow bend for running.'],
 ['runElbowSwingBend','Running extra bend',0,70,1,'deg','Extra forearm flexion during running swing.'],
];
export const armReferenceKeys=[...new Set([...armControls.map(c=>c[0]),'idleArmAbduction','idleElbowBend','idleArmForward','armSwingDamping','armInertia','shoulderForward','fingerCurl','fingerFrequency'])];
export function originalArmSettings(){return Object.fromEntries(armReferenceKeys.map(key=>[key,defaultConfig[key]]));}
