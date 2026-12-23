#pragma once

// The vertical swipe between Start and All Apps.
float SwipeShare(float from, float upDip, float height);   // 0: Start, 1: All Apps; `from` as the finger went down
bool SwipeEndsOnApps(float share, float upVelocity);       // DIP/s; from 500 on its direction decides, else the nearer page
