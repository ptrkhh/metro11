#include "check.h"
#include "pose.h"

int main() {
    // right: charms-style bar, never further in than fully open
    CHECK(PoseFor(Edge::Right, 1800, 500, 1920, 1280) == CardPose{1834, 0, 86, 1280});
    CHECK(PoseFor(Edge::Right, 1900, 500, 1920, 1280) == CardPose{1900, 0, 86, 1280});
    // left: card vertically centred, right edge at the finger
    CHECK(PoseFor(Edge::Left, 300, 500, 1920, 1280) == CardPose{-468, 384, 768, 512});
    // top: card centred on the finger
    CHECK(PoseFor(Edge::Top, 960, 400, 1920, 1280) == CardPose{576, 144, 768, 512});
}
