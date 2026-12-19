1. With a smaller FOV (<90 degrees) and sufficiently low arrival offset,
crashes will always occur due to blind spots. Additionally, with a small FOV
and tiny arrival offset, the robots will never detect each other (which is why
the bottom left of the `fov_x_offset` heatmap is dark blue).

2. With a large enough FOV (>90 degrees) and sufficiently low reaction time 
(ex: 100ms), crashes will never occur regardless of the arrival offset (since 
there are no blind spots). The `fov_x_offset` heatmap shows this.

3. With a small FOV (55 degrees) and modest arrival offset (300ms), the 
reaction time is a hard threshold for crashes, mostly regardless of the 
camera range. The reason is because the narrow FOV implies detection will 
happen close to the intersection (for any camera range >20cm), and 
there is only so much time left to stop. The 
`range_x_reaction_low_fov` heatmap shows this.

4. With a large FOV (100 degrees) and modest arrival offset (300ms), the
reaction time is no longer a hard threshold (up to 500ms) as long as the 
camera range is long enough. The reason is because the wide FOV means the 
detection can happen at longer distances from the intersection, so the robots 
have more time to react. The `range_x_reaction_high_fov` heatmap shows this.


These results can be generalized if you do the math. I'm lazy.

TODO: do the math.
