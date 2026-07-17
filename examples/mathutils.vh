// mathutils.vh - a Vex header: shared structs & functions, meant to be
// pulled into a script with:   import "mathutils.vh";
// Header files are just ordinary Vex source - there's no special syntax
// inside them, only a naming convention (.vh vs .vex).

struct Vector2 {
    x, y
}

fn vec_add(a, b) {
    return Vector2 { x: a.x + b.x, y: a.y + b.y };
}

fn vec_length(v) {
    return sqrt(v.x * v.x + v.y * v.y);
}

fn vec_to_string(v) {
    return "(" + str(v.x) + ", " + str(v.y) + ")";
}
