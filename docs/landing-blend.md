# Walking and landing transitions

The accepted Enhanced Camera visibility build is archived in
`out/animation-accepted.json`. This follow-up targets the pose discontinuity
between procedural locomotion, native jumping/landing, and resumed locomotion.
It does not change controller velocity, collision, gravity, or jump impulses.

The previous bridge handed unarmed flight directly back to native animation.
Armed flight retained weapon weight but restarted the locomotion helper on
return to ground. The first valid response then replaced the native landing
pose immediately. Those separate handoffs need continuity even when the
helper takes several frames to respond.

Transition state belongs to each actor. Supported stairs and normal walking
remain the same locomotion source; their frequent support changes must not
restart a transition. Menus, Pip-Boy use and excluded actions must immediately
return ownership to native animation. Rendering bounds must be refreshed
after the final blended pose, using the accepted visibility repair.

The transition carries decaying local joint rotation and visual pelvis
displacement from the outgoing pose. Planted feet are solved back onto their
contact targets; swing feet retain the blend. Weapon grips and the Enhanced
Camera upper-body pose keep their existing controllers. Recoil and bullet
reactions are applied after the transition, rather than being filtered with it.
Pelvis correction and leg reach are bounded, so an extreme pose difference
can retain some discontinuity instead of stretching limbs or losing contact.

The candidate also includes the separately tested first-person startup
calibration correction. The accepted visibility build remains the rollback
reference; neither change replaces the Enhanced Camera third-person arms.

## In-game acceptance

Compare walking into a jump and landing while holding movement, then repeat
while releasing movement before touchdown. Repeat unarmed, with a pistol,
and with a two-handed weapon, in third person and Enhanced Camera first person.
Check interrupted jumps, small drops and descending stairs. Look for abrupt
knee/pelvis changes, foot penetration, sliding and loss of weapon grip.
Open and close the Pip-Boy after switching views. F8 should restore native
animation without leaving a residual pose.

Automated pose checks establish numerical continuity and ownership; visual
smoothness and foot contact quality still require this in-game comparison.
