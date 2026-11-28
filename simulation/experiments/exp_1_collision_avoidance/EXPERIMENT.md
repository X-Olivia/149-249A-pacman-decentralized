# Experiment: Camera-Based Collision Avoidance at an Intersection

## Research Question

Can a forward-facing camera let ghosts avoid crashing at an
intersection, and what camera specs and speeds does that require?

## Setup

Two ghosts drive along perpendicular tape toward an intersection.
Each one stops as soon as its camera detects the other.

Detection is defined as one robot being within half of the horizontal FOV 
of the other robot (plus also being in range, and the camera actually detecting 
the object). So given robots A and B, let `a_dist_int, b_dist_int` 
be the distance of each robot to the intersection, and the detection criteria
can be formulated for Robot A as:

```
(b_dist_int / a_dist_int) < tan(FOV / 2)
```
or for Robot B as:
```
(a_dist_int / b_dist_int) < tan(FOV / 2)
```

## Variables

**Independent Variables:**
- FOV (Horizontal): 40-120 degrees (the ESP32-CAM is approx 52-55 degrees)
- Max Range: 25-100cm
- FPS: 5-20Hz
- Detection Probability: 50-100%
- Reaction Time to Detection: 0-500ms
- Robot Speed: 15-45 cm/s
- Intersection Arrival Time Offset: 0-2s (0 means both robots arrive at 
the same time)

**Control Variables:** 
- Robot Diameter: 10cm.
- Difference in Robot Speeds: 0 (both robots travel at same rate).
- Difference in Robot Camera Spec: Both robots always have the same specs.
- Intersection Setup: Perpendicular crossing.

**Dependent Variables:** 
- Whether a crash occurs (i.e., robot centers closer than one robot diameter).
- Distance at first detection (if the robots did not crash).

## Prediction

1. Given the FOV is less than 90 degrees, and the arrival times are nearly equal, 
the ghosts should always crash into each other, regardless of the speed and
camera specs (due to blind spots).
2. If the FOV is greater than 90 degrees, or the arrival times are noticeably,
different, then the crash rate will decrease proportionally to the speed
decreasing and camera specs improving.

## Method

- 100 repetitions per configuration. Report the crash rate for the 100 reps.
- Sweep one variable at a time around baseline values, plus heatmaps for
  (FOV x ArrivalTime) and (FPS x Speed).
- Unique RNG seed per repetition.
- Fixed time step of 1ms.
- Output one CSV row per trial.

## Ideas

Possible fixes to blind spot problem:
- Get camera lens with wider FOV.
- Have the robots detect intersections, and wait and look for others 
before passing.
- Get rid of hard 90 degree turns, and either have sharp but obtuse turns, or
have much smoother turns (like a roundabout).
