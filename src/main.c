/*
 * MP3 Tag Reader and Editor
 * Copyright (c) 2026 Contributors. Licensed under the MIT License.
 *
 * File: src/main.c
 * Description:
 *   Command-line interface entry point for viewing, editing, deleting,
 *   and extracting album artwork from MP3 ID3 tags.
 */

#include "edit.h"
#include "id3.h"
#include "view.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

static char **win32_get_utf8_argv(int *argc_out)
{
    int wargc = 0;
    LPWSTR *wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    if (!wargv || wargc <= 0) {
        return NULL;
    }

    char **uargv = (char **)calloc((size_t)wargc + 1U, sizeof(char *));
    if (!uargv) {
        LocalFree(wargv);
        return NULL;
    }

    for (int i = 0; i < wargc; i++) {
        int needed = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, NULL, 0, NULL, NULL);
        if (needed <= 0) {
            for (int j = 0; j < i; j++) {
                free(uargv[j]);
            }
            free(uargv);
            LocalFree(wargv);
            return NULL;
        }
        uargv[i] = (char *)malloc((size_t)needed);
        if (!uargv[i]) {
            for (int j = 0; j < i; j++) {
                free(uargv[j]);
            }
            free(uargv);
            LocalFree(wargv);
            return NULL;
        }
        WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, uargv[i], needed, NULL, NULL);
    }

    LocalFree(wargv);
    *argc_out = wargc;
    return uargv;
}

static void win32_free_utf8_argv(int argc, char **argv)
{
    if (!argv) {
        return;
    }
    for (int i = 0; i < argc; i++) {
        free(argv[i]);
    }
    free(argv);
}
#endif

static void print_usage_hint(const char *prog)
{
    fprintf(stderr, "INFO: Use \"%s -h\" or \"%s --help\" for usage details.\n", prog, prog);
}

static void print_help(const char *prog)
{
    printf("MP3 Tag Reader and Editor (v%s)\n", MP3_TOOL_VERSION);
    printf("Supports ID3v1, ID3v1.1, ID3v2.2, ID3v2.3, and ID3v2.4 metadata.\n\n");
    printf("Usage:\n");
    printf("  View tags       : %s -v <file.mp3>\n", prog);
    printf("  Edit tag(s)     : %s -e <file.mp3> <modifier> \"<value>\" [<modifier> \"<value>\" ...]\n", prog);
    printf("                    %s -e <modifier> \"<value>\" <file.mp3>\n", prog);
    printf("  Delete one tag  : %s -d <file.mp3> <modifier>\n", prog);
    printf("                    %s -d <modifier> <file.mp3>\n", prog);
    printf("  Delete all tags : %s -D <file.mp3>\n", prog);
    printf("  Extract art     : %s -x <file.mp3> [output_image]\n", prog);
    printf("  Show version    : %s -V | --version\n", prog);
    printf("  Show help       : %s -h | --help\n\n", prog);
    printf("Tag Modifiers:\n");
    printf("  -t, --title     Title (TIT2)\n");
    printf("  -a, --artist    Artist (TPE1)\n");
    printf("  -A, --album     Album (TALB)\n");
    printf("  -y, --year      Year (TYER / TDRC)\n");
    printf("  -T, --track     Track number (TRCK)\n");
    printf("  -g, --genre     Genre / Content type (TCON)  [alias: -G]\n");
    printf("  -c, --comment   Comment (COMM)\n");
    printf("  -C, --composer  Composer (TCOM)\n");
    printf("  -p, --art       Embedded Album Art (APIC)    [for -d deletion]\n\n");
    printf("Examples:\n");
    printf("  %s -v samples/sample.mp3\n", prog);
    printf("  %s -e samples/sample.mp3 -t \"Midnight Echo\" -a \"Nova\"\n", prog);
    printf("  %s -e -y \"2026\" samples/sample.mp3\n", prog);
    printf("  %s -x samples/sample.mp3 cover.png\n", prog);
    printf("  %s -d -c samples/sample.mp3\n", prog);
    printf("  %s -D samples/sample.mp3\n", prog);
}

static OperationType parse_operation(const char *arg)
{
    if (!arg) return OP_UNSUPPORTED;
    if (strcmp(arg, "-v") == 0 || strcmp(arg, "--view") == 0)        return OP_VIEW;
    if (strcmp(arg, "-e") == 0 || strcmp(arg, "--edit") == 0)        return OP_EDIT;
    if (strcmp(arg, "-d") == 0 || strcmp(arg, "--delete") == 0)      return OP_DELETE_TAG;
    if (strcmp(arg, "-D") == 0 || strcmp(arg, "--delete-all") == 0)  return OP_DELETE_ALL;
    if (strcmp(arg, "-x") == 0 || strcmp(arg, "--extract-art") == 0) return OP_EXTRACT_ART;
    if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0)        return OP_HELP;
    if (strcmp(arg, "-V") == 0 || strcmp(arg, "--version") == 0)     return OP_VERSION;
    return OP_UNSUPPORTED;
}

static int handle_edit(int argc, char *argv[])
{
    if (argc < 5) {
        fprintf(stderr, "ERROR: Insufficient arguments for edit mode.\n");
        print_usage_hint(argv[0]);
        return EXIT_FAILURE;
    }

    const char *filepath = NULL;
    TagEditSpec edits[MAX_BATCH_EDITS];
    size_t edit_count = 0U;

    /* Form 1: -e <modifier> <value> <file.mp3> */
    if (argc == 5 && id3_parse_modifier(argv[2]) != FIELD_NONE) {
        edits[0].field = id3_parse_modifier(argv[2]);
        edits[0].value = argv[3];
        edit_count = 1U;
        filepath = argv[4];
    } else {
        /* Form 2: -e <file.mp3> <modifier> <value> [<modifier> <value> ...] */
        filepath = argv[2];
        int i = 3;
        while (i < argc) {
            TagField f = id3_parse_modifier(argv[i]);
            if (f == FIELD_NONE) {
                fprintf(stderr, "ERROR: Unknown modifier '%s'.\n", argv[i]);
                print_usage_hint(argv[0]);
                return EXIT_FAILURE;
            }
            if (i + 1 >= argc) {
                fprintf(stderr, "ERROR: Missing value after modifier '%s'.\n", argv[i]);
                print_usage_hint(argv[0]);
                return EXIT_FAILURE;
            }
            if (edit_count >= MAX_BATCH_EDITS) {
                fprintf(stderr, "ERROR: Maximum %d tag edits allowed per command.\n", MAX_BATCH_EDITS);
                return EXIT_FAILURE;
            }
            edits[edit_count].field = f;
            edits[edit_count].value = argv[i + 1];
            edit_count++;
            i += 2;
        }
    }

    if (edit_count == 0U || !filepath) {
        fprintf(stderr, "ERROR: Invalid edit syntax.\n");
        print_usage_hint(argv[0]);
        return EXIT_FAILURE;
    }

    if (edit_mp3_tags(filepath, edits, edit_count) != STATUS_SUCCESS) {
        return EXIT_FAILURE;
    }

    /* Display updated tags for immediate confirmation */
    return (view_mp3_tags(filepath) == STATUS_SUCCESS) ? EXIT_SUCCESS : EXIT_FAILURE;
}

static int handle_delete_tag(int argc, char *argv[])
{
    if (argc != 4) {
        fprintf(stderr, "ERROR: Expected '-d <file.mp3> <modifier>' or '-d <modifier> <file.mp3>'.\n");
        print_usage_hint(argv[0]);
        return EXIT_FAILURE;
    }

    const char *filepath = NULL;
    TagField field = id3_parse_modifier(argv[2]);

    if (field != FIELD_NONE) {
        filepath = argv[3];
    } else {
        filepath = argv[2];
        field = id3_parse_modifier(argv[3]);
    }

    if (field == FIELD_NONE) {
        fprintf(stderr, "ERROR: Unknown tag modifier.\n");
        print_usage_hint(argv[0]);
        return EXIT_FAILURE;
    }

    return (delete_mp3_tag(filepath, field) == STATUS_SUCCESS) ? EXIT_SUCCESS : EXIT_FAILURE;
}

static int run_cli(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "ERROR: Incorrect format of command line arguments.\n");
        print_usage_hint(argv[0]);
        return EXIT_FAILURE;
    }

    OperationType op = parse_operation(argv[1]);

    switch (op) {
        case OP_HELP:
            print_help(argv[0]);
            return EXIT_SUCCESS;

        case OP_VERSION:
            printf("mp3_tag_reader v%s\n", MP3_TOOL_VERSION);
            return EXIT_SUCCESS;

        case OP_VIEW:
            if (argc != 3) {
                fprintf(stderr, "ERROR: Expected '%s -v <file.mp3>'.\n", argv[0]);
                print_usage_hint(argv[0]);
                return EXIT_FAILURE;
            }
            return (view_mp3_tags(argv[2]) == STATUS_SUCCESS) ? EXIT_SUCCESS : EXIT_FAILURE;

        case OP_EDIT:
            return handle_edit(argc, argv);

        case OP_DELETE_TAG:
            return handle_delete_tag(argc, argv);

        case OP_DELETE_ALL:
            if (argc != 3) {
                fprintf(stderr, "ERROR: Expected '%s -D <file.mp3>'.\n", argv[0]);
                print_usage_hint(argv[0]);
                return EXIT_FAILURE;
            }
            return (delete_all_mp3_tags(argv[2]) == STATUS_SUCCESS) ? EXIT_SUCCESS : EXIT_FAILURE;

        case OP_EXTRACT_ART:
            if (argc < 3 || argc > 4) {
                fprintf(stderr, "ERROR: Expected '%s -x <file.mp3> [output_image]'.\n", argv[0]);
                print_usage_hint(argv[0]);
                return EXIT_FAILURE;
            }
            return (extract_album_art(argv[2], (argc == 4) ? argv[3] : NULL) == STATUS_SUCCESS)
                ? EXIT_SUCCESS : EXIT_FAILURE;

        case OP_UNSUPPORTED:
        default:
            fprintf(stderr, "ERROR: Unsupported option '%s'.\n", argv[1]);
            print_usage_hint(argv[0]);
            return EXIT_FAILURE;
    }
}

int main(int argc, char *argv[])
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    int uargc = 0;
    char **uargv = win32_get_utf8_argv(&uargc);
    if (uargv) {
        int rc = run_cli(uargc, uargv);
        win32_free_utf8_argv(uargc, uargv);
        return rc;
    }
#endif
    return run_cli(argc, argv);
}
