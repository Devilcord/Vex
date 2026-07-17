#include "vex.h"

#define VEX_VERSION "1.0.0"

static void print_usage(const char *prog) {
    printf("Vex " VEX_VERSION " - a small scripting language\n\n");
    printf("Usage:\n");
    printf("  %s <script.vex>      Run a Vex source file\n", prog);
    printf("  %s -v | --version    Print version\n", prog);
    printf("  %s -h | --help       Show this help\n", prog);
    printf("\nFile types:\n");
    printf("  .vex   Vex Script        - runnable source file\n");
    printf("  .vh    Vex Header File   - shared structs/functions, pulled in with import \"file.vh\";\n");
}

int main(int argc, char **argv) {
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    if (strcmp(argv[1], "-v") == 0 || strcmp(argv[1], "--version") == 0) {
        printf("vex %s\n", VEX_VERSION);
        return 0;
    }
    if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
        print_usage(argv[0]);
        return 0;
    }

    const char *path = argv[1];
    char *source = read_file_contents(path);
    if (!source) {
        fprintf(stderr, "vex: could not open file '%s'\n", path);
        return 1;
    }

    TokenList tokens = lex(source);
    AstNode *program = parse(tokens, path);
    interpret_program(program, path);

    free(source);
    return 0;
}
