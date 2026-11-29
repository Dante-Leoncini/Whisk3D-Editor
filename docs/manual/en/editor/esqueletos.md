# Armatures

## Armature Edit Mode

| Function | Description | Shortcut |
|---|---|---|
| Select | Picks a bone tip or the whole bone; dragging moves it right away. | Click; <kbd>Shift</kbd> adds |
| All / None | Selects or deselects all the bones. | <kbd>A</kbd> / <kbd>Alt+A</kbd> |
| Extrude Bone | Creates a new bone from each selected tip. | <kbd>E</kbd> |
| Move / Rotate / Scale | With axes and planes as usual. | <kbd>G</kbd> / <kbd>R</kbd> / <kbd>S</kbd> |
| Duplicate | Copies the bones and leaves them grabbed. | <kbd>Shift+D</kbd> |
| Delete | Deletes the bones (their children move to the grandparent). | <kbd>X</kbd> or <kbd>Delete</kbd> |
| Set Parent | Keep Offset or Connected. | <kbd>Ctrl+P</kbd> |
| Disconnect / Clear Parent | Releases the bone from its parent. | <kbd>Alt+P</kbd> |

## Pose Mode

Armatures only. Used to pose and animate.

| Function | Description | Shortcut |
|---|---|---|
| Select bone | Picks a bone. | Click; <kbd>Shift</kbd> adds |
| Move / Rotate / Scale | Poses the selected bones. | <kbd>G</kbd> / <kbd>R</kbd> / <kbd>S</kbd> |
| Clear Location / Rotation / Scale | Returns the bone to its rest pose in that channel. | <kbd>Alt+G</kbd> / <kbd>Alt+R</kbd> / <kbd>Alt+S</kbd> |
| Insert Keyframe | Stores the pose at the current frame. | <kbd>I</kbd> / <kbd>Shift+I</kbd> |

## Armature strips in a scene

In a **scene** animation (a cutscene or a film, not a game), each armature can play one of its clips in a **strip**:
the scene frame where it starts and how it plays. That way the scene timeline moves every character together. If the
armature comes from a **proxy** (or a prefab instance), the strip names it `<proxy>/<armature>`: three proxies of the
same alien have three "Marciano", and each one dances its own clip.

Like Blender's NLA strips:

| Value | What it does |
|---|---|
| Frame | The scene frame where the strip starts. Before it, the armature holds the clip's first pose. |
| Scale | How many scene frames each clip frame lasts: 2 plays it at half speed and 0.5 at double speed. With a scale, the pose is interpolated between two clip frames. |
| Repeat | How many times it plays in a row (2.5 = two and a half times). Each repetition goes back to the start; after the last one it holds the pose where it ended. |
| Clip range | From which clip frame to which one it plays (Blender's "Action Clip"). Without it, the whole clip. |

In the `.w3d` they live in `animations.scenes[].armatures`:
`{"armature": "Alien_2/Marciano", "clip": "Alien_2", "frame": 1, "scale": 0.77, "repeat": 5, "clipStart": 2, "clipEnd": 55}`
(values left at their defaults are not written).
