#pragma once
// L3 is a dedicated 3D filter gesture. Its previous configured job is still
// accessible using the existing F modifier. The diagnostic R3+L3 chord never
// produces a texture change, in either press/release order.
enum class AzL3Action { Ignore, Cycle, LegacyDown, LegacyUp };
class AzL3Gesture {
    bool left_=false, right_=false, blocked_=false, legacy_=false;
public:
    void right(bool down) {
        if (down && left_) blocked_=true;
        right_=down;
    }
    AzL3Action left(bool down, bool modifier) {
        if (down==left_) return AzL3Action::Ignore;
        left_=down;
        if (down) {
            blocked_=right_;
            legacy_=modifier;
            return legacy_ ? AzL3Action::LegacyDown : AzL3Action::Ignore;
        }
        const bool old_legacy=legacy_;
        const bool old_blocked=blocked_;
        blocked_=legacy_=false;
        return old_legacy ? AzL3Action::LegacyUp : old_blocked ? AzL3Action::Ignore : AzL3Action::Cycle;
    }
    void reset() { left_=right_=blocked_=legacy_=false; }
};
static inline int az_texture_mode(int v) { return v==1||v==3 ? v : 0; }
static inline int az_texture_next(int v) { return v==0 ? 1 : v==1 ? 3 : 0; }
static inline int az_texture_index(int v) { return v==1 ? 1 : v==3 ? 2 : 0; }
static inline int az_texture_value(int i) { return i==1 ? 1 : i==2 ? 3 : 0; }
static inline const char* az_texture_label(int v) { return v==1 ? "Bilinear" : v==3 ? "Three-point" : "Nearest"; }
