#include "pose.h"
#include <algorithm>

CardPose PoseFor(Edge e, float fingerX, float fingerY, float monW, float monH) {
    if (e == Edge::Right) return {std::max(monW - kBarWidthDip, fingerX), 0, kBarWidthDip, monH};
    const float w = monW * 2 / 5, h = monH * 2 / 5;
    if (e == Edge::Left) return {fingerX - w, (monH - h) / 2, w, h};
    return {fingerX - w / 2, fingerY - h / 2, w, h};
}
