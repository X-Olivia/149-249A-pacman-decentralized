# Experiment: Capture Performance with Camera Usage Ghost Policy

## Research Question

How much faster can a ghost algorithm that uses cameras locate a stationary
robot (pacman) when compared with a random movement policy?

## Setup

Fixed maze setup with varying types of intersections. The Ghost and Pacman
start at random intersections in the maze, and for each starting placement,
the ghost algorithm is varied to measure differences in capture time.
Since either policy might never converge, the experiments will
run up to a fixed timeout (ex: 600 seconds).

Let "Simple Camera Policy" be the name of the new ghost policy that uses a
camera. Here is how it works:
- While driving straight along a line, continually monitor the camera, and each 
time Pacman is spotted, note its angle and use that to determine the next turn 
at an intersection.
- When an intersection is reached that has more than one possible turn,
there are two cases for how to move next:
  1. If the ghost has already decided a next move, turn in that direction if possible 
    (or make the next best choice if not possible).
  2. Otherwise, rotate 360 degrees in-place to try and locate Pacman:
    - If Pacman is found during the rotation, and the turn is not a 180, 
      turn in that direction.
    - Otherwise, turn randomly.

## Variables

**Independent Variables:**
- Ghost Algorithm: Random Policy vs Simple Camera Policy.
- Starting Position and Orientation of the Ghost and Pacman.
- Maximum Range of Camera: 25cm, 50cm, 75cm, 100cm.

**Control Variables:** 
- Robot Diameter: 10cm.
- Capture Criteria: Ghost within one diameter of Pacman.
- Robot Speed: 30cm/s.
- Rotation Speed: 90 degrees/sec.
- Number of Ghosts: 1.
- Maze Setup.
  - Intersection spacing is 30cm.
- Timeout: 600s.
- Remaining Camera Specs (other than max range): Take on default values.

**Dependent Variables:** 
- Capture Time.
- Whether the experiment timed out (in case no capture occurred).

## Prediction

1. For the first plot, as the initial distance increases, there is a threshold
where the ghost algorithm will become noticeably faster (by >50-100s).
2. For the second plot, for each initial distance, as the max range increases, 
there is a threshold where the ghost algorithm will become noticeably faster 
(but the threshold will be different depending on the initial distance).

## Method

- Fix 100 different starting positions + orientations for use in experiments. 
The starting positions should be varied enough so that some start the two robots 
close, and others start the two robots far away.
- Let the set of all configurations be defined by sweeping across each of the
configuration variables. So two ghost algorithms, the fixed set of 100 starting
positions, and 4 values for the maximum range of the camera.
- Perform 100 repetitions per configuration.
- Plots:
  1. Group the starting positions into bins (close: <60cm, moderate: 60-120cm, 
     far: >120cm). For each bin, have a bar per algorithm indicating the 
     median + 5th and 95th percentile capture time (using the standard max 
     range of 50cm). So in total, one graph with 3 pairs of bars.
  2. Group the starting positions into bins, where each bin is a separate graph.
     For each graph, have 4 pairs of bars, one for each maximum range. Still use
     the same statistics as before.
- Unique RNG seed per position+repetition pair. Each different policy and max range
within this pair use the same RNG seed.
- Fixed time step of 10ms.
- Output one CSV row per trial/repetition.
