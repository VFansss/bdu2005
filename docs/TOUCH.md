# Touch

What can be done with a finger, or with the mouse, on the picture of the game. Everything else is played with the buttons on the screen, a gamepad or the keyboard. It works the same on Windows, web and Android.

Update the row when a command is added or changed. How it is made is in [FEATURES.md](FEATURES.md#touching-the-game), what works and what was tried in [COMPATIBILITY.md](COMPATIBILITY.md).

## Menus and scenes

| Where | Touch | Commands |
| --- | --- | --- |
| Menus and pauses | **Yes** | Put the finger on an entry to select it, move to correct, lift to choose. BACK and SELECT at the bottom work too |
| Volume, in the options | **Yes** | The bar follows the finger |
| Screens with nothing to choose | **Yes** | Tap to go on |
| Choosing a module of the bomb | **Yes** | Tap the module in the middle to open it. Tap an arrow, or the module beside it, to go there. The bomb can also be dragged |
| Movies and scenes | No | The SKIP button on the screen, in place of START |

## Minigames

The names are those of [COMPATIBILITY.md](COMPATIBILITY.md#minigames).

| Picture | Minigame | Touch | Commands |
| --- | --- | --- | --- |
| ![Wires](../media/minigames/wires.png) | Wires (`Wires`) | **Yes** | Tap a tile: it turns by 90 degrees clockwise. Hold it for about half a second: it turns the other way |
| ![Mirrors](../media/minigames/mirrors.png) | Mirrors (`Mirror`) | **Yes** | Hold a laser to charge it, lift the finger to shoot. Tap a mirror on a round base: it turns, once for each tap. Tap a mirror on a square base to select it, then tap the cell where it must go: it finds the way by itself. It can also be dragged. Touching another mirror selects that one |
| ![Pulleys, gears and belts](../media/minigames/pulleys.png) | Pulleys, gears and belts (`Pulley`) | **Yes** | Tap a gear that can move: it is taken, and its arrows appear. Tap the square where it must go: it finds the way by itself, and a gear with a belt stops where the belt is at its longest. The silver gears are fixed. With the crank selected, as it is at the start, a stick appears wherever the finger comes down: go round with the finger to turn the crank |
| ![Balls](../media/minigames/balls.png) | Balls (`Ball`) | **Yes** | Tap a ball to take it. Then a stick appears wherever the finger comes down, and stays there: the farther the finger goes, the more the board leans. Tap without moving to leave the ball, when it is almost still. With no ball taken, a tap beside the balls goes to the next one, also when it is out of the picture, and dragging the finger takes the one that is selected |
| ![Detonator Rods](../media/minigames/detonator-rods.png) | Detonator Rods (`DetonatorRods`) | **Yes** | Hold a finger on the rod in front, anywhere in the middle of the picture, until it is out; released too early, it slides back. Swipe sideways, or tap a rod at the side, or anywhere to the left or right of the one in front, to turn to the next one |
| ![Robot](../media/minigames/robot.png) | Robot (`Robot`) | **Yes** | Tap a card at the bottom, then another: they change places. A card can also be dragged onto another. Tap the play sign to start. While the robot moves, the CANCEL button calls it back |
| ![Train](../media/minigames/train.png) | Train (`Train`) | **Yes** | Tap a junction to switch it. While the train is on it the game refuses |
| ![Maze Chase](../media/minigames/maze-chase.png) | Maze Chase (`MazeChaseFollow`) | **Yes** | Touch a place: the robot goes there by the shortest way. Keep the finger down and move it to lead the robot |
| ![Matching Pairs](../media/minigames/matching-pairs.png) | Matching Pairs (`MatchingPairs`) | **Yes** | Tap a card to turn it |
| ![Moving Cups](../media/minigames/moving-cups.png) | Moving Cups (`MovingCups`) | **Yes** | When the cups stand still, tap the one to open |
| ![Deflector](../media/minigames/deflector.png) | Deflector (`Deflections`) | **Yes** | Hold a finger on the picture and move it sideways: the mirror follows, at its own speed in the game |
| ![Evasion](../media/minigames/evasion.png) | Evasion (`Connections`) | **Yes** | Touch anywhere: a stick appears there, stays there while the finger moves, and goes away with it |
| ![Detonator Lasers](../media/minigames/detonator-lasers.png) | Detonator Lasers (`Hex`) | **Yes** | Tap a cell: it is Cross on that cell. Touch the rail around the board: the nearest detector goes there and follows the finger |
| ![Follow Sequence](../media/minigames/follow-sequence.png) | Follow Sequence (`FollowSequence`) | **Yes** | Tap the buttons on the board |
| ![Audio Pulse](../media/minigames/audio-pulse.png) | Audio Pulse (`Pulse`) | **Yes** | The four buttons Triangle, Circle, Cross and Square stay on the screen |
| ![Nodes](../media/minigames/nodes.png) | Nodes (`NodeGraph`) | **Yes** | Tap anywhere: it is Cross |

A tap outside the board does nothing.

## The buttons on the screen

Where the picture can be touched, the first game starts without the buttons. Once brought back, they go away after four taps on the picture, or about two seconds of a finger that stays. Without them there are only two things: the gamepad at the top left, which brings the buttons back, and START - HOLD MENU at the top right, where a tap is START and holding it opens the menu. In debug mode DEFUSE stays too. The next time the game starts as it was left.
