// stringutils.vh - small string-handling helpers shared across scripts.
// Import with:  import "stringutils.vh";

fn starts_with(s, prefix) {
    if (len(prefix) > len(s)) {
        return false;
    }
    for i in range(0, len(prefix)) {
        if (s[i] != prefix[i]) {
            return false;
        }
    }
    return true;
}

fn ends_with(s, suffix) {
    let offset = len(s) - len(suffix);
    if (offset < 0) {
        return false;
    }
    for i in range(0, len(suffix)) {
        if (s[offset + i] != suffix[i]) {
            return false;
        }
    }
    return true;
}

fn trim(s) {
    let start = 0;
    let end = len(s);
    while (start < end && (s[start] == " " || s[start] == "\t" || s[start] == "\n")) {
        start = start + 1;
    }
    while (end > start && (s[end - 1] == " " || s[end - 1] == "\t" || s[end - 1] == "\n")) {
        end = end - 1;
    }
    let result = "";
    for i in range(start, end) {
        result = result + s[i];
    }
    return result;
}

fn repeat(s, times) {
    let result = "";
    for i in range(0, times) {
        result = result + s;
    }
    return result;
}

fn pad_left(s, width, padChar) {
    let result = s;
    while (len(result) < width) {
        result = padChar + result;
    }
    return result;
}
