#pragma once

// The bottom-left corner's Start tip (spec 9.3): the cursor reaching the corner's pixel shows it; leaving the tip
// hides it. After Reset (the tip was clicked, or Start opened or closed some other way) the corner counts again only
// once the cursor has left it.
enum class TipEvent { None, Show, Hide };

class StartCorner {
public:
    TipEvent Update(bool inCorner, bool onTip);   // every cursor sample: on the corner's pixel? anywhere on the tip?
    void Reset();
    bool Showing() const { return showing_; }

private:
    bool showing_ = false, armed_ = true;
};
