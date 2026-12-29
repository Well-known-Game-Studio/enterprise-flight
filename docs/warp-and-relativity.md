# Warp and relativity

[Back to the README](../README.md) · [All the docs](README.md)

The game starts in the classic view of warp, streaks and a flash. This page is about the other one.

Alongside the classic streak-and-flash, the ship has a view of faster-than-light travel rendered as the physics says it would look: aberration crowds the whole sky toward the bow and empties the sky astern, the Doppler shift blues what is ahead and reddens what is behind, and other ships at warp are seen through their own light, which means several of them at once. It is a post-process on the real frame (U switches, or `ship warpvis real` in the console), so planets, stations, the sun and other ships all go through it, and the effects below are not canned animations but what the camera sees of the live scene.

## What our own warp looks like

Our own jump to warp 2 beside the Earth-like world, chase camera: the planet is gone in the flash, the star field crowds toward the bow and blue-shifts, and the sun slides in from the edge of the view:

https://github.com/user-attachments/assets/1738271c-bc6a-420f-ac5a-80bc6b9d363a

Warp 1, 1.5, 2 and 2.5 with the sun 70° off the bow, out of the frame to starboard. Aberration carries it into view and toward the bow a step at a time, the shift whitens it, and by warp 2.5 almost the whole sky is in the forward hemisphere:

https://github.com/user-attachments/assets/3bc08613-48fd-4179-9288-74d31f00863b

Dropping out of warp at the ringed ice giant, flown by the autopilot. At warp the giant ahead is a crushed, brightened blue blob among the crowded stars; at the drop the sky relaxes outward and the giant is there with its rings and two moons, forty thousand kilometres off, with the edge of the nebula beyond it filling the left of the view:

https://github.com/user-attachments/assets/22a90b0a-2f92-49e9-901d-b05951614d72

The same jump from the captain's chair, the sun coming onto the viewscreen as the ship works up to warp 2:

https://github.com/user-attachments/assets/d4212a68-c7ba-4f40-9a71-c494fa83895e

Transwarp, above warp 9.9, is a thousand times faster again and the view says so. The aberration clamp rises from warp 9.9's ring of stars to a knot ahead of the bow, and the Doppler shift runs off the ends of the visible band: what is ahead goes violet and then ultraviolet-black, what is behind goes red and then fades to nothing, and the beamed light ahead collapses into a violet halo with a white core. The run-up from warp 5 to 9.99, chase camera:

https://github.com/user-attachments/assets/4c279b67-d5eb-4a97-a27a-04332f1b8c9b

## What another ship's warp looks like

Other ships at warp are drawn where their light is, with the visual light speed scaled down (`ship cscale`) so the sweeps span seconds instead of microseconds. Light from the point of the track nearest you arrives first, and the images then run outward along the track in both directions from that point. Head-on arrival: the ship pops into view at its arrival point first, and an after-image then runs backward up the track, red-shifted and shrinking, until it replaces the old pre-departure image:

https://github.com/user-attachments/assets/090eb0fe-ecf2-4f09-8250-cb81ca560c56

Across the bow: a ship nine kilometres to port warps to a point ahead and the track crosses the view. The ship is seen at the destination before its old image at the departure point has gone, and a red-shifted copy runs back along the track to meet it:

https://github.com/user-attachments/assets/5243ab51-0288-4dac-94b7-830d4300cf68

Departure from alongside: the live ship is gone in a blink, the image of it before departure stays where it was, then runs up the track after it, red-shifted and dimming:

https://github.com/user-attachments/assets/7803ede5-cecd-4408-b4d0-a2e8efa686b4

<img width="49%" alt="Three images of one ship on its warp track: the live ship at the arrival point, the red-shifted after-image running back, and the old image still at the departure point" src="media/still_rel_images.jpg" /> <img width="49%" alt="The sun carried toward the bow at warp 2.5, with the stars crowded forward" src="media/still_rel_sun.jpg" />

## Wormholes

`ship wormhole spawn` opens a pair of mouths, one ahead of the ship and one by another star, and the ship can be flown through. It is not a doorway painted on a disc. The mouth has the shape worked out for the film *Interstellar* (James, von Tunzelmann, Franklin and Thorne, 2015): light is traced through it, so the far side's sky, sun and worlds stand in the disc, bent as they should be, and this side's sky is bent round the rim. Inside, the view is of both skies at once, and the ship comes out by the other star with no cut.

`ship wormhole goto <throat radii>` parks the ship at a distance to look at it, and `ship wormhole info` reads out its size and where it leads.
