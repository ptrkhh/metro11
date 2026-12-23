#include "turn.h"
#include <iterator>

namespace {
// Out is Share plus what is left of the last runs. A run moves Share to its end at once and adds the difference, which then
// runs out on the main curve. So nothing jumps, whatever is still running.
constexpr const wchar_t* kRests[] = {L"A", L"B", L"C", L"D"};
}   // namespace

Turn::Turn() {
    const auto c = ui::Compositor();
    motion_ = c.CreatePropertySet();
    for (const wchar_t* s : {L"Share", L"A", L"B", L"C", L"D", kProperty}) motion_.InsertScalar(s, 0);
    const auto out = c.CreateExpressionAnimation(L"Clamp(m.Share + m.A + m.B + m.C + m.D, 0, 1)");
    out.SetReferenceParameter(L"m", motion_);
    motion_.StartAnimation(kProperty, out);
}

void Turn::Follow(float share) {
    share_ = share;
    motion_.InsertScalar(L"Share", share);
}

void Turn::To(bool out, int ms) {
    const float rest = share_ - (out ? 1.0f : 0.0f);
    // ponytail: a fifth run before the first one's end cuts that one's last bit off
    const wchar_t* name = kRests[next_++ % std::size(kRests)];
    motion_.StopAnimation(name);
    motion_.InsertScalar(name, rest);   // for a frame drawn before the animation starts
    ui::Animate(motion_, name, rest, 0, 0, ms);
    Follow(out ? 1.0f : 0.0f);
    endMs_ = GetTickCount64() + ULONGLONG(ms);
}

void Turn::Reset() {
    for (const wchar_t* name : kRests) {
        motion_.StopAnimation(name);
        motion_.InsertScalar(name, 0);
    }
    Follow(0);
    endMs_ = 0;
}
