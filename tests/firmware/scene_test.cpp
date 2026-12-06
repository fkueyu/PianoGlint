#include "../../firmware/piano_glint/src/scenes.h"
#include "../../firmware/piano_glint/src/piano_keys.h"

#include <assert.h>

int main() {
    PedalSceneTrigger trigger;
    assert(!trigger.feed({0xb0, 66, 127}));
    trigger.configure(66);
    assert(!trigger.feed({0xb0, 64, 127}));
    assert(!trigger.feed({0xb0, 66, 63}));
    assert(trigger.feed({0xb0, 66, 64}));
    assert(!trigger.feed({0xb0, 66, 100}));
    assert(!trigger.feed({0xb0, 66, 0}));
    assert(trigger.feed({0xb0, 66, 127}));
    assert(trigger.feed({0xb1, 66, 127}));
    trigger.configure(0);
    assert(!trigger.feed({0xb0, 66, 127}));

    trigger.configure(67, PedalEdge::Release);
    assert(!trigger.feed({0xb0, 67, 0}));
    assert(!trigger.feed({0xb0, 67, 64}));
    assert(!trigger.feed({0xb0, 67, 127}));
    assert(!trigger.feed({0xb1, 67, 0}));
    assert(trigger.feed({0xb0, 67, 63}));
    assert(!trigger.feed({0xb0, 67, 0}));
    assert(!trigger.feed({0xb0, 67, 127}));
    trigger.reset();
    assert(!trigger.feed({0xb0, 67, 0}));

    PianoKeys piano;
    piano.feed({0xb0, 67, 100});
    PedalSceneTrigger restart;
    restart.configure(67, PedalEdge::Press, piano.heldPedal(67));
    assert(!restart.feed({0xb0, 67, 127}));  // Held when following begins.
    assert(!restart.feed({0xb0, 67, 0}));
    assert(restart.feed({0xb0, 67, 127}));
    assert(!restart.feed({0xb0, 67, 90}));
    assert(!trigger.feed({0xb0, 67, 127}, true));
    assert(!trigger.feed({0xb0, 67, 0}));  // Leaving practice before lifting cannot switch the scene.
    assert(!trigger.feed({0xb0, 67, 127}));
    assert(trigger.feed({0xb0, 67, 0}));
    assert(!restart.feed({0xb0, 121, 0}));
    assert(restart.feed({0xb0, 67, 127}));
    assert(nextScene(-1, 3) == 0);
    assert(nextScene(1, 3) == 2);
    assert(nextScene(2, 3) == 0);
    assert(nextScene(1, 0) == -1);
}
