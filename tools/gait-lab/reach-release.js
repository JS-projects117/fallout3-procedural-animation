// Adapter for a game-owned root: upstream normally controls acceleration itself.
// Shorten stance through the existing phase/events to release a receding stance
// foot. Never teleport a planted foot or clamp the final pelvis pose.
export function installReachRelease(human,rig,proportions) {
  const controller=human.locomotion,gait=controller.gait,advance=gait.update.bind(gait);
  const legLength=proportions.upper+proportions.lower;
  const diagnostics={assistedFrames:0,turnReplans:0};
  const previousHip={};
  let turnRisk=1,steadyTime=0;
  const cycleTravel=()=>legLength*(1+.45*(1-turnRisk));
  const cycleFrequency=gait.cycleFrequency.bind(gait);
  // Keep the tight reach budget for starts and turns; after one second of
  // steady travel, ease toward a longer cycle and slower cadence.
  // Mouse yaw cannot demand arbitrarily fast stepping.
  gait.cycleFrequency=(speed,angularSpeed=0)=>{
    const target=Math.max(speed/cycleTravel(),Math.min(3,cycleFrequency(speed,Math.min(3,Math.abs(angularSpeed)))));
    return target;
  };

  // The original arm normalization assumes the configured long stride. Our
  // shorter corrective steps otherwise suppress shoulder swing almost entirely.
  const updateArms=controller.arms.update.bind(controller.arms);
  controller.arms.update=motion=>{
    const original=motion.stepLength||controller.config.stepLength;
    const actual=controller.body.state.speed/Math.max(2*gait.frequency,.1);
    const stepLength=Math.max(original/1.8,Math.min(original,Math.max(legLength*.25,actual)));
    updateArms({...motion,stepLength});
  };
  // Upstream landingLead omits angular speed when estimating stance duration.
  // Use the same shorter stance that the gait actually schedules during turns;
  // otherwise the landing target keeps the long straight-walk forward lead.
  // Install only on the game/editable controller, preserving the reference.
  const landingLead=controller.landingLead.bind(controller);
  controller.landingLead=speed=>{
    const straight=gait.stanceDuration(speed);
    const turning=gait.stanceDuration(speed,Math.abs(controller.body.state.angularVelocity));
    return landingLead(speed)*Math.min(1,turning/Math.max(straight,1e-6));
  };
  // The stock controller retargets only for speed changes. Game movement can
  // change direction immediately: reuse its continuous swing retarget once
  // per step when the travel direction has changed substantially.
  const plannedDirection={};
  const planLanding=controller.planSwingLanding.bind(controller);
  controller.planSwingLanding=(foot,...args)=>{
    planLanding(foot,...args);
    plannedDirection[foot.side]=controller.body.state.velocity.clone();
  };
  const retarget=controller.retargetSwing.bind(controller);
  controller.retargetSwing=foot=>{
    const old=plannedDirection[foot.side],now=controller.body.state.velocity;
    const intent=controller.swingIntent[foot.side];
    const swing=foot.swing;
    if(old&&old.length()>.2&&now.length()>.2&&old.angleTo(now)>.35&&!intent.replanned&&swing.t<.65){
      swing.previousEnd.copy(swing.end);
      swing.previousEndRotation.copy(swing.endRotation);
      const wasGoingUp=swing.end.y>swing.start.y;
      const angularSpeed=Math.abs(controller.body.state.angularVelocity);
      const remaining=(1-swing.t)*gait.swingDuration(controller.speed,angularSpeed,gait.duty[foot.side]);
      controller.planSwingLanding(foot,remaining,angularSpeed);
      if((swing.end.y>swing.start.y)!==wasGoingUp)swing.end.y=swing.previousEnd.y;
      diagnostics.turnReplans++;
      intent.replanned=true;
      swing.retargetFrom=swing.t;
      return;
    }
    retarget(foot);
  };
  gait.update=(dt,speed,angularSpeed=0)=>{
    steadyTime=Math.abs(angularSpeed)<.4&&Math.abs(controller.body.state.acceleration)<1.5?steadyTime+dt:0;
    turnRisk=steadyTime<1?1:Math.max(0,turnRisk-dt*.8);
    if(gait.mode==='walk'&&(speed>.05||angularSpeed>.1)){
      for(const side of ['left','right']){
        const hip=rig.bones[side+'Thigh'].getWorldPosition(controller.body.state.position.clone());
        const hipVelocity=previousHip[side]?hip.clone().sub(previousHip[side]).divideScalar(dt):controller.body.state.velocity;
        previousHip[side]=hip.clone();
        if(!gait.isStance(side))continue;
        const foot=controller.feet[side].planted;
        const dx=hip.x-foot.x,dz=hip.z-foot.z,distance=Math.hypot(dx,dz);
        const velocity=hipVelocity;
        const outward=distance>.001?(dx*velocity.x+dz*velocity.z)/distance:0;
        const frequency=Math.max(gait.frequency,gait.cycleFrequency(speed,angularSpeed),.1);
        // Leave room for the existing swing takeoff / unloading interval.
        // A quarter-leg horizontal budget starts release well before full reach.
        let seconds=outward>.01?Math.max(dt*.5,(legLength*.25-distance)/outward):Infinity;
        // Limit hip-to-planted-foot yaw without twisting the planted foot in
        // place. Let the normal liftoff/swing events put it down facing the turn.
        if(angularSpeed>.1){
          const forward=controller.body.state.forward.clone().set(0,0,-1).applyQuaternion(controller.feet[side].plantedRotation);
          const footYaw=Math.atan2(forward.x,-forward.z),bodyYaw=-controller.body.state.heading;
          const twist=Math.abs(Math.atan2(Math.sin(bodyYaw-footYaw),Math.cos(bodyYaw-footYaw)));
          seconds=Math.min(seconds,Math.max(dt*.5,(.60-twist)/angularSpeed));
        }
        if(!Number.isFinite(seconds))continue;
        const duty=gait.footPhase(side)+seconds*frequency;
        const safeDuty=Math.max(.3,gait.footPhase(side)+.00001,duty);
        if(safeDuty<gait.duty[side]){gait.duty[side]=safeDuty;diagnostics.assistedFrames++;}
      }
    }else{delete previousHip.left;delete previousHip.right;}
    const target=gait.cycleFrequency(speed,angularSpeed);
    gait.frequency=Math.max(gait.frequency,speed/cycleTravel());
    gait.frequency+=Math.max(-6*dt,Math.min(6*dt,target-gait.frequency));
    return advance(dt,speed,angularSpeed);
  };
  return diagnostics;
}
