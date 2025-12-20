#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <clib/alib_protos.h>
#include <libraries/gadtools.h>
#include <libraries/iffparse.h>
#include <libraries/mui.h>
#include <libraries/asl.h>
#include <intuition/classusr.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/muimaster.h>
#include <proto/dos.h>
#include <proto/asl.h>
#include <proto/graphics.h>
#include <graphics/view.h>
#include <utility/hooks.h>
#include <workbench/workbench.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

#include <mui/TextEditor_mcc.h>

#ifndef IPTR
typedef ULONG IPTR;
#define IPTR_DEFINED 1
#endif

/* --- OS4 library interfaces --- */
struct Library *MUIMasterBase = NULL;
struct MUIMasterIFace *IMUIMaster = NULL;
struct IntuitionBase *IntuitionBase = NULL;
struct IntuitionIFace *IIntuition = NULL;
struct Library *AslBase = NULL;
struct AslIFace *IAsl = NULL;
struct Library *GraphicsBase = NULL;
struct GraphicsIFace *IGraphics = NULL;

/* Menu IDs for MUIA_Application_MenuAction */
enum
{
    MEN_PROJECT = 1,
    MEN_NEW_TAB,
    MEN_OPEN,
    MEN_SAVE,
    MEN_CLOSE_TAB,
    MEN_QUIT,
    MEN_EDIT,
    MEN_COPY,
    MEN_PASTE,
    MEN_UNDO,
    MEN_RECOLOR,
    MEN_THEME,
    MEN_THEME_DARK,
    MEN_THEME_LIGHT,
    MEN_THEME_SOLAR
};

static struct NewMenu menuBar[] =
{
    { NM_TITLE, (STRPTR)"Project", 0, 0, 0, (APTR)MEN_PROJECT },
    { NM_ITEM,  (STRPTR)"New Tab", (STRPTR)"N", 0, 0, (APTR)MEN_NEW_TAB },
    { NM_ITEM,  (STRPTR)"Open...", (STRPTR)"O", 0, 0, (APTR)MEN_OPEN },
    { NM_ITEM,  (STRPTR)"Save...", (STRPTR)"S", 0, 0, (APTR)MEN_SAVE },
    { NM_ITEM,  (STRPTR)"Close Tab", (STRPTR)"W", 0, 0, (APTR)MEN_CLOSE_TAB },
    { NM_ITEM,  (STRPTR)"Quit",    (STRPTR)"Q", 0, 0, (APTR)MEN_QUIT },
    { NM_TITLE, (STRPTR)"Edit",    0, 0, 0, (APTR)MEN_EDIT },
    { NM_ITEM,  (STRPTR)"Copy",    NULL, 0, 0, (APTR)MEN_COPY },
    { NM_ITEM,  (STRPTR)"Paste",   NULL, 0, 0, (APTR)MEN_PASTE },
    { NM_ITEM,  (STRPTR)"Undo",    NULL, 0, 0, (APTR)MEN_UNDO },
    { NM_ITEM,  (STRPTR)"Recolor", (STRPTR)"R", 0, 0, (APTR)MEN_RECOLOR },
    { NM_TITLE, (STRPTR)"Theme",   0, 0, 0, (APTR)MEN_THEME },
    { NM_ITEM,  (STRPTR)"Dark+",   0, 0, 0, (APTR)MEN_THEME_DARK },
    { NM_ITEM,  (STRPTR)"Light",   0, 0, 0, (APTR)MEN_THEME_LIGHT },
    { NM_ITEM,  (STRPTR)"Solar",   0, 0, 0, (APTR)MEN_THEME_SOLAR },
    { NM_END,   NULL,               0, 0, 0, 0 }
};

/* --- UI state --- */
struct _FRPartial {
    APTR  rf_Reserved1;
    char *rf_File;
    char *rf_Dir;
};

static APTR app = NULL;
static APTR window = NULL;
static APTR register_group = NULL;
static APTR status_text = NULL;
static APTR btn_new = NULL;
static APTR btn_open = NULL;
static APTR btn_save = NULL;
static APTR btn_copy = NULL;
static APTR btn_paste = NULL;
static APTR btn_undo = NULL;
static APTR hist_pop = NULL;
static APTR hist_list = NULL;
static APTR hist_string = NULL;

static char status_buf[256];

#define MAX_TABS 16
#define MAX_HISTORY 10
#define HISTORY_PREVIEW_LEN 48
#define HISTORY_ENTRY_MAX 2048

struct Tab
{
    APTR page;
    APTR editor;
    char path[1024];
    char title[64];
};

static struct Tab tabs[MAX_TABS];
static STRPTR tab_titles[MAX_TABS + 1];
static LONG tab_count = 0;
static STRPTR history_full[MAX_HISTORY];
static LONG history_count = 0;
static LONG current_theme = 0;

/* --- Clipboard history helpers --- */
static const char *history_preview(const char *text)
{
    static char buf[HISTORY_PREVIEW_LEN + 1];
    size_t i = 0;
    BOOL prev_space = FALSE;

    if (!text || text[0] == '\0')
        return "History";

    while (*text && i < HISTORY_PREVIEW_LEN)
    {
        unsigned char c = (unsigned char)*text++;
        if (c == '\n' || c == '\r' || c == '\t' || c < ' ')
            c = ' ';

        if (c == ' ')
        {
            if (prev_space)
                continue;
            prev_space = TRUE;
        }
        else
        {
            prev_space = FALSE;
        }

        buf[i++] = (char)c;
    }

    while (i > 0 && buf[i - 1] == ' ')
        i--;

    buf[i] = '\0';
    return buf[0] ? buf : "History";
}

static void update_history_label(const char *text)
{
    if (!hist_string)
        return;
    set(hist_string, MUIA_String_Contents, (IPTR)history_preview(text));
}

static void add_history_entry(const char *text)
{
    if (!hist_list || !text || text[0] == '\0')
        return;
    if (history_count > 0 && history_full[0] && strcmp(history_full[0], text) == 0)
    {
        update_history_label(text);
        return;
    }
    size_t len = strlen(text);
    if (len > HISTORY_ENTRY_MAX)
        len = HISTORY_ENTRY_MAX;
    STRPTR copy = (STRPTR)AllocVecTags((ULONG)len + 1, AVT_ClearWithValue, 0, TAG_DONE);
    if (!copy)
        return;
    memcpy(copy, text, len);
    copy[len] = '\0';

    if (history_count == MAX_HISTORY)
    {
        history_count--;
        if (history_full[history_count])
        {
            FreeVec(history_full[history_count]);
            history_full[history_count] = NULL;
        }
        DoMethod(hist_list, MUIM_List_Remove, MUIV_List_Remove_Last);
    }

    for (LONG i = history_count; i > 0; i--)
        history_full[i] = history_full[i - 1];
    history_full[0] = copy;
    history_count++;

    DoMethod(hist_list, MUIM_List_InsertSingle, (IPTR)history_preview(copy), MUIV_List_Insert_Top);
    update_history_label(copy);
}

/* --- Syntax coloring --- */
enum
{
    COLOR_NORMAL = 0,
    COLOR_KEYWORD,
    COLOR_STRING,
    COLOR_COMMENT,
    COLOR_NUMBER,
    COLOR_TYPE,
    COLOR_IDENT,
    COLOR_PREPROC,
    COLOR_CONSTANT,
    COLOR_COUNT
};

static LONG color_map[COLOR_COUNT];
static BOOL colors_ready = FALSE;
static struct ColorMap *colors_cm = NULL;

struct Theme
{
    const char *name;
    const char *background;
    ULONG colors[COLOR_COUNT];
};

static const struct Theme themes[] = {
    {
        "Dark+",
        "2:r2b3a33",
        { 0xFFFFFF, 0x9FC5FF, 0xA8F4A0, 0xC6D2D9, 0xFF9FC4, 0x9EE8FF, 0xFFFFFF, 0xD8B7FF, 0xFFD6A6 }
    },
    {
        "Light",
        "2:rf5f5f5",
        { 0x1E1E1E, 0x1C4ACB, 0x2D7D46, 0x6B7280, 0xB00020, 0x00678F, 0x1E1E1E, 0x7A3E9D, 0xB45309 }
    },
    {
        "Solar",
        "2:r002b36",
        { 0x93A1A1, 0xB58900, 0x2AA198, 0x586E75, 0xD33682, 0x268BD2, 0x93A1A1, 0x6C71C4, 0xCB4B16 }
    }
};

static const char *c_keywords[] = {
    "auto","break","case","char","const","continue","default","do","double",
    "else","enum","extern","float","for","goto","if","inline","int","long",
    "register","restrict","return","short","signed","sizeof","static","struct",
    "switch","typedef","union","unsigned","void","volatile","while",
    "_Bool","_Complex","_Imaginary",
    NULL
};

static const char *c_types[] = {
    "uint8","uint16","uint32","uint64","int8","int16","int32","int64",
    "ULONG","LONG","UWORD","WORD","UBYTE","BYTE","APTR","STRPTR","BOOL",
    "size_t","ssize_t",
    NULL
};

static const char *c_constants[] = {
    "NULL","TRUE","FALSE",
    NULL
};

static BOOL has_suffix(const char *tok, size_t len, const char *suffix)
{
    size_t slen = strlen(suffix);
    if (len < slen)
        return FALSE;
    return (strncmp(tok + (len - slen), suffix, slen) == 0);
}

static BOOL is_type_like(const char *tok, size_t len)
{
    if (len == 0)
        return FALSE;
    if (tok[0] < 'A' || tok[0] > 'Z')
        return FALSE;
    if (has_suffix(tok, len, "IFace"))
        return TRUE;
    if (has_suffix(tok, len, "Base"))
        return TRUE;
    return FALSE;
}

static ULONG rgb_comp(ULONG rgb, int shift)
{
    return ((rgb >> shift) & 0xff) << 24;
}

static ULONG rgb_r(ULONG rgb) { return rgb_comp(rgb, 16); }
static ULONG rgb_g(ULONG rgb) { return rgb_comp(rgb, 8); }
static ULONG rgb_b(ULONG rgb) { return rgb_comp(rgb, 0); }

static const struct Theme *get_theme(void)
{
    return &themes[current_theme];
}

static void update_status(const char *msg)
{
    if (!msg) msg = "";
    strncpy(status_buf, msg, sizeof(status_buf) - 1);
    status_buf[sizeof(status_buf) - 1] = '\0';
    if (status_text)
        set(status_text, MUIA_Text_Contents, status_buf);
}

/* --- Selection capture for history --- */
static void capture_selection_to_history(APTR editor_obj)
{
    ULONG marked = FALSE;

    get(editor_obj, MUIA_TextEditor_AreaMarked, &marked);
    if (marked)
    {
        STRPTR text = NULL;
        ULONG sx = 0, sy = 0, ex = 0, ey = 0;
        DoMethod(editor_obj, MUIM_TextEditor_BlockInfo, &sx, &sy, &ex, &ey);
        struct MUIP_TextEditor_ExportBlock msg = {
            MUIM_TextEditor_ExportBlock,
            MUIF_TextEditor_ExportBlock_TakeBlock,
            sx, sy, ex, ey
        };
        text = (STRPTR)DoMethodA(editor_obj, (Msg)&msg);

        if (text)
        {
            add_history_entry(text);
            FreeVec(text);
        }
    }
}

/* --- Tab helpers --- */
static const char *basename_from_path(const char *path)
{
    const char *slash = strrchr(path, '/');
    const char *colon = strrchr(path, ':');
    const char *p = slash;
    if (colon && (!p || colon > p))
        p = colon;
    return p ? p + 1 : path;
}

static void update_tab_title(LONG idx)
{
    if (idx < 0 || idx >= tab_count)
        return;
    if (tabs[idx].path[0] == '\0')
        snprintf(tabs[idx].title, sizeof(tabs[idx].title), "Untitled");
    else
        snprintf(tabs[idx].title, sizeof(tabs[idx].title), "%s", basename_from_path(tabs[idx].path));
}

static void refresh_titles(void)
{
    LONG i;
    for (i = 0; i < tab_count; i++)
        tab_titles[i] = tabs[i].title;
    tab_titles[tab_count] = NULL;
    if (register_group)
        set(register_group, MUIA_Register_Titles, tab_titles);
}

static LONG get_active_tab_index(void)
{
    LONG idx = 0;
    if (register_group)
        get(register_group, MUIA_Group_ActivePage, &idx);
    if (idx < 0 || idx >= tab_count)
        idx = 0;
    return idx;
}

static struct Tab *get_active_tab(void)
{
    return (tab_count > 0) ? &tabs[get_active_tab_index()] : NULL;
}

static APTR get_active_editor(void)
{
    struct Tab *tab = get_active_tab();
    return tab ? tab->editor : NULL;
}

static APTR create_editor_page(APTR *out_editor)
{
    APTR vprop = PropObject,
        PropFrame,
        MUIA_Prop_Horiz, FALSE,
        MUIA_FixWidth, 10,
    End;

    APTR editor = TextEditorObject,
        MUIA_TextEditor_FixedFont, TRUE,
        MUIA_TextEditor_WrapMode,  TRUE,
        MUIA_TextEditor_Slider, vprop,
        MUIA_TextEditor_AutoClip, TRUE,
        MUIA_Background, (IPTR)get_theme()->background,
    End;

    APTR page = HGroup,
        Child, editor,
        Child, vprop,
    End;

    if (out_editor)
        *out_editor = editor;
    return page;
}

/* --- Library open/close --- */
static BOOL open_libraries(void)
{
    MUIMasterBase = OpenLibrary("muimaster.library", 20);
    if (!MUIMasterBase)
        return FALSE;
    IMUIMaster = (struct MUIMasterIFace *)GetInterface(MUIMasterBase, "main", 1, NULL);
    if (!IMUIMaster)
        return FALSE;

    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 50);
    if (!IntuitionBase)
        return FALSE;
    IIntuition = (struct IntuitionIFace *)GetInterface((struct Library *)IntuitionBase, "main", 1, NULL);
    if (!IIntuition)
        return FALSE;

    AslBase = OpenLibrary("asl.library", 50);
    if (!AslBase)
        return FALSE;
    IAsl = (struct AslIFace *)GetInterface(AslBase, "main", 1, NULL);
    if (!IAsl)
        return FALSE;

    DOSBase = (struct DosLibrary *)OpenLibrary("dos.library", 50);
    if (!DOSBase)
        return FALSE;
    IDOS = (struct DOSIFace *)GetInterface((struct Library *)DOSBase, "main", 1, NULL);
    if (!IDOS)
        return FALSE;

    return TRUE;
}

static void release_color_map(void)
{
    if (!colors_ready || !colors_cm)
        return;
    for (size_t i = 0; i < COLOR_COUNT; i++)
    {
        if (color_map[i] >= 0)
            ReleasePen(colors_cm, color_map[i]);
    }
    colors_ready = FALSE;
    colors_cm = NULL;
}

static void close_libraries(void)
{
    release_color_map();
    if (IGraphics) { DropInterface((struct Interface *)IGraphics); IGraphics = NULL; }
    if (GraphicsBase) { CloseLibrary(GraphicsBase); GraphicsBase = NULL; }
    if (IDOS) { DropInterface((struct Interface *)IDOS); IDOS = NULL; }
    if (DOSBase) { CloseLibrary((struct Library *)DOSBase); DOSBase = NULL; }
    if (IAsl) { DropInterface((struct Interface *)IAsl); IAsl = NULL; }
    if (AslBase) { CloseLibrary(AslBase); AslBase = NULL; }
    if (IIntuition) { DropInterface((struct Interface *)IIntuition); IIntuition = NULL; }
    if (IntuitionBase) { CloseLibrary((struct Library *)IntuitionBase); IntuitionBase = NULL; }
    if (IMUIMaster) { DropInterface((struct Interface *)IMUIMaster); IMUIMaster = NULL; }
    if (MUIMasterBase) { CloseLibrary(MUIMasterBase); MUIMasterBase = NULL; }
}

/* --- Color palette --- */
static BOOL init_color_map(void)
{
    struct Window *win = NULL;
    if (colors_ready)
        return TRUE;

    GraphicsBase = OpenLibrary("graphics.library", 50);
    if (!GraphicsBase)
        return FALSE;
    IGraphics = (struct GraphicsIFace *)GetInterface(GraphicsBase, "main", 1, NULL);
    if (!IGraphics)
        return FALSE;

    get(window, MUIA_Window_Window, &win);
    if (!win || !win->WScreen)
        return FALSE;

    colors_cm = win->WScreen->ViewPort.ColorMap;
    if (!colors_cm)
        return FALSE;

    const struct Theme *theme = get_theme();
    for (size_t i = 0; i < COLOR_COUNT; i++)
    {
        ULONG rgb = theme->colors[i];
        color_map[i] = ObtainBestPenA(colors_cm, rgb_r(rgb), rgb_g(rgb), rgb_b(rgb), NULL);
    }

    colors_ready = TRUE;
    return TRUE;
}

/* --- Colorizer --- */
static void apply_color_map(APTR editor_obj)
{
    if (!editor_obj)
        return;
    if (!colors_ready && !init_color_map())
        return;
    set(editor_obj, MUIA_TextEditor_ColorMap, color_map);
    set(editor_obj, MUIA_TextEditor_Pen, COLOR_NORMAL);
}

static BOOL is_keyword(const char *tok, size_t len, const char *const *list)
{
    size_t i;
    for (i = 0; list[i]; i++)
    {
        if (strlen(list[i]) == len && strncmp(list[i], tok, len) == 0)
            return TRUE;
    }
    return FALSE;
}

static void set_color_block(APTR editor_obj, ULONG x1, ULONG y1, ULONG x2, ULONG y2, ULONG color)
{
    if (y2 == y1 && x2 <= x1)
        return;
    DoMethod(editor_obj, MUIM_TextEditor_SetBlock,
        x1, y1, x2, y2,
        MUIF_TextEditor_SetBlock_Color, color);
}

static void apply_syntax_colors(APTR editor_obj)
{
    STRPTR text = (STRPTR)DoMethod(editor_obj, MUIM_TextEditor_ExportText);
    if (!text)
        return;

    set(editor_obj, MUIA_TextEditor_Quiet, TRUE);
    apply_color_map(editor_obj);

    DoMethod(editor_obj, MUIM_TextEditor_SetBlock,
        0, 0,
        MUIV_TextEditor_SetBlock_Max, MUIV_TextEditor_SetBlock_Max,
        MUIF_TextEditor_SetBlock_Color, COLOR_NORMAL);

    BOOL in_block_comment = FALSE;
    ULONG y = 0;
    const char *p = text;

    while (*p)
    {
        const char *line = p;
        size_t line_len = 0;
        while (line[line_len] && line[line_len] != '\n')
            line_len++;

        size_t x = 0;
        while (x < line_len && (line[x] == ' ' || line[x] == '\t'))
            x++;
        if (x < line_len && line[x] == '#')
        {
            set_color_block(editor_obj, 0, y, (ULONG)line_len, y, COLOR_PREPROC);
            p += line_len;
            if (*p == '\n')
            {
                p++;
                y++;
            }
            continue;
        }
        x = 0;
        while (x < line_len)
        {
            if (in_block_comment)
            {
                size_t start = x;
                while (x < line_len)
                {
                    if (x + 1 < line_len && line[x] == '*' && line[x + 1] == '/')
                    {
                        x += 2;
                        in_block_comment = FALSE;
                        break;
                    }
                    x++;
                }
                if (x > start)
                    set_color_block(editor_obj, (ULONG)start, y, (ULONG)x, y, COLOR_COMMENT);
                continue;
            }

            if (x + 1 < line_len && line[x] == '/' && line[x + 1] == '/')
            {
                set_color_block(editor_obj, (ULONG)x, y, (ULONG)line_len, y, COLOR_COMMENT);
                break;
            }

            if (x + 1 < line_len && line[x] == '/' && line[x + 1] == '*')
            {
                size_t start = x;
                x += 2;
                in_block_comment = TRUE;
                while (x < line_len)
                {
                    if (x + 1 < line_len && line[x] == '*' && line[x + 1] == '/')
                    {
                        x += 2;
                        in_block_comment = FALSE;
                        break;
                    }
                    x++;
                }
                if (x > start)
                    set_color_block(editor_obj, (ULONG)start, y, (ULONG)x, y, COLOR_COMMENT);
                continue;
            }

            if (line[x] == '"' || line[x] == '\'')
            {
                char quote = line[x];
                size_t start = x;
                x++;
                while (x < line_len)
                {
                    if (line[x] == '\\' && x + 1 < line_len)
                    {
                        x += 2;
                        continue;
                    }
                    if (line[x] == quote)
                    {
                        x++;
                        break;
                    }
                    x++;
                }
                if (x > start)
                    set_color_block(editor_obj, (ULONG)start, y, (ULONG)x, y, COLOR_STRING);
                continue;
            }

            if (isalpha((unsigned char)line[x]) || line[x] == '_')
            {
                size_t start = x;
                x++;
                while (x < line_len && (isalnum((unsigned char)line[x]) || line[x] == '_'))
                    x++;
                size_t len = x - start;
                if (is_keyword(line + start, len, c_keywords))
                    set_color_block(editor_obj, (ULONG)start, y, (ULONG)x, y, COLOR_KEYWORD);
                else if (is_keyword(line + start, len, c_types))
                    set_color_block(editor_obj, (ULONG)start, y, (ULONG)x, y, COLOR_TYPE);
                else if (is_keyword(line + start, len, c_constants))
                    set_color_block(editor_obj, (ULONG)start, y, (ULONG)x, y, COLOR_CONSTANT);
                else if (is_type_like(line + start, len))
                    set_color_block(editor_obj, (ULONG)start, y, (ULONG)x, y, COLOR_TYPE);
                else
                    set_color_block(editor_obj, (ULONG)start, y, (ULONG)x, y, COLOR_IDENT);
                continue;
            }

            if (isdigit((unsigned char)line[x]))
            {
                size_t start = x;
                x++;
                while (x < line_len && (isalnum((unsigned char)line[x]) || line[x] == 'x' || line[x] == 'X'))
                    x++;
                if (x > start)
                    set_color_block(editor_obj, (ULONG)start, y, (ULONG)x, y, COLOR_NUMBER);
                continue;
            }

            if (line[x] != ' ' && line[x] != '\t')
                set_color_block(editor_obj, (ULONG)x, y, (ULONG)(x + 1), y, COLOR_IDENT);
            x++;
        }

        p += line_len;
        if (*p == '\n')
        {
            p++;
            y++;
        }
    }

    FreeVec(text);
    set(editor_obj, MUIA_TextEditor_Quiet, FALSE);
}

/* --- File requesters and IO --- */
static BOOL pick_file(const char *title, BOOL saveMode, char *buf, size_t buflen)
{
    struct Window *win = NULL;
    if (!window || !IAsl || !buf || buflen == 0)
        return FALSE;

    get(window, MUIA_Window_Window, &win);

    struct FileRequester *fr = AllocAslRequestTags(ASL_FileRequest,
        ASLFR_Window, (ULONG)win,
        ASLFR_TitleText, (ULONG)title,
        ASLFR_DoSaveMode, (ULONG)saveMode,
        ASLFR_SleepWindow, TRUE,
        ASLFR_RejectIcons, TRUE,
        ASLFR_InitialDrawer, (ULONG)"PROGDIR:",
        TAG_DONE);

    if (!fr)
        return FALSE;

    BOOL ok = FALSE;
    if (AslRequest(fr, NULL))
    {
        struct _FRPartial *partial = (struct _FRPartial *)fr;
        if (partial->rf_File && partial->rf_Dir)
        {
            strncpy(buf, partial->rf_Dir, buflen - 1);
            buf[buflen - 1] = '\0';
            size_t len = strlen(buf);
            if (len > 0 && buf[len - 1] != '/' && buf[len - 1] != ':')
            {
                if (len < buflen - 1)
                {
                    buf[len] = '/';
                    buf[len + 1] = '\0';
                    len++;
                }
            }
            size_t remain = (buflen > len) ? (buflen - len - 1) : 0;
            if (remain > 0)
                strncat(buf, partial->rf_File, remain);
            ok = TRUE;
        }
    }

    FreeAslRequest(fr);
    return ok;
}

/* --- File open/save --- */
static BOOL editor_is_empty(APTR editor_obj)
{
    STRPTR text = (STRPTR)DoMethod(editor_obj, MUIM_TextEditor_ExportText);
    BOOL empty = (!text || text[0] == '\0');
    if (text)
        FreeVec(text);
    return empty;
}

static BOOL load_file_into_tab(struct Tab *tab, const char *path)
{
    if (!tab || !path || !path[0])
        return FALSE;

    FILE *fp = fopen(path, "rb");
    if (!fp)
        return FALSE;

    if (fseek(fp, 0, SEEK_END) != 0)
    {
        fclose(fp);
        return FALSE;
    }

    long size = ftell(fp);
    if (size < 0)
    {
        fclose(fp);
        return FALSE;
    }

    if (fseek(fp, 0, SEEK_SET) != 0)
    {
        fclose(fp);
        return FALSE;
    }

    STRPTR buf = (STRPTR)AllocVecTags((ULONG)size + 1, AVT_ClearWithValue, 0, TAG_DONE);
    if (!buf)
    {
        fclose(fp);
        return FALSE;
    }

    size_t read = fread(buf, 1, (size_t)size, fp);
    fclose(fp);
    buf[read] = '\0';

    set(tab->editor, MUIA_TextEditor_Contents, (IPTR)buf);
    set(tab->editor, MUIA_TextEditor_ImportHook, MUIV_TextEditor_ImportHook_Plain);
    snprintf(tab->path, sizeof(tab->path), "%s", path);
    update_tab_title((LONG)(tab - tabs));
    refresh_titles();
    apply_syntax_colors(tab->editor);

    FreeVec(buf);
    return TRUE;
}

static BOOL save_file_from_tab(struct Tab *tab, const char *path)
{
    if (!tab || !path || !path[0])
        return FALSE;

    STRPTR text = (STRPTR)DoMethod(tab->editor, MUIM_TextEditor_ExportText);
    if (!text)
        return FALSE;

    FILE *fp = fopen(path, "wb");
    if (!fp)
    {
        FreeVec(text);
        return FALSE;
    }

    size_t len = strlen(text);
    size_t written = fwrite(text, 1, len, fp);
    fclose(fp);
    FreeVec(text);

    if (written != len)
        return FALSE;

    snprintf(tab->path, sizeof(tab->path), "%s", path);
    update_tab_title((LONG)(tab - tabs));
    refresh_titles();
    return TRUE;
}

/* --- Tabs: add/close/load/save --- */
static void apply_color_map_all(void)
{
    LONG i;
    for (i = 0; i < tab_count; i++)
        apply_color_map(tabs[i].editor);
}

static void apply_theme(LONG theme_idx, BOOL recolor_all)
{
    if (theme_idx < 0 || theme_idx >= (LONG)(sizeof(themes) / sizeof(themes[0])))
        return;
    current_theme = theme_idx;
    release_color_map();

    if (status_text)
        set(status_text, MUIA_Background, (IPTR)get_theme()->background);
    for (LONG i = 0; i < tab_count; i++)
        set(tabs[i].editor, MUIA_Background, (IPTR)get_theme()->background);

    apply_color_map_all();
    if (recolor_all)
    {
        for (LONG i = 0; i < tab_count; i++)
            apply_syntax_colors(tabs[i].editor);
    }
}

static LONG add_tab(const char *path)
{
    if (tab_count >= MAX_TABS)
        return -1;

    APTR ed = NULL;
    APTR page = create_editor_page(&ed);
    if (!page || !ed)
        return -1;

    DoMethod(register_group, MUIM_Group_InitChange);
    DoMethod(register_group, MUIM_Group_AddTail, page);
    DoMethod(register_group, MUIM_Group_ExitChange);

    tabs[tab_count].page = page;
    tabs[tab_count].editor = ed;
    tabs[tab_count].path[0] = '\0';
    update_tab_title(tab_count);
    tab_count++;
    refresh_titles();

    if (colors_ready)
        apply_color_map(ed);

    set(register_group, MUIA_Group_ActivePage, tab_count - 1);

    if (path && path[0])
        load_file_into_tab(&tabs[tab_count - 1], path);

    return tab_count - 1;
}

static void close_tab(LONG idx)
{
    if (idx < 0 || idx >= tab_count)
        return;

    if (tab_count <= 1)
    {
        set(tabs[0].editor, MUIA_TextEditor_Contents, (IPTR)"");
        tabs[0].path[0] = '\0';
        update_tab_title(0);
        refresh_titles();
        return;
    }

    DoMethod(register_group, MUIM_Group_InitChange);
    DoMethod(register_group, MUIM_Group_Remove, tabs[idx].editor);
    DoMethod(register_group, MUIM_Group_ExitChange);
    MUI_DisposeObject(tabs[idx].page);

    for (; idx < tab_count - 1; idx++)
        tabs[idx] = tabs[idx + 1];

    tab_count--;
    refresh_titles();

    if (idx >= tab_count)
        idx = tab_count - 1;
    set(register_group, MUIA_Group_ActivePage, idx);
}

static BOOL open_path_in_tab(const char *path)
{
    struct Tab *tab = get_active_tab();
    if (!tab || !path || !path[0])
        return FALSE;

    if (tab->path[0] == '\0' && editor_is_empty(tab->editor))
    {
        return load_file_into_tab(tab, path);
    }

    return (add_tab(path) >= 0);
}

/* --- Drag and drop --- */
static uint32 AppMsgFunc(struct Hook *hook, APTR obj, APTR msg)
{
    (void)hook;
    (void)obj;
    struct AppMessage *amsg = *(struct AppMessage **)msg;
    int i;

    if (!amsg)
        return 0;

    for (i = 0; i < (int)amsg->am_NumArgs; i++)
    {
        struct WBArg *ap = &amsg->am_ArgList[i];
        char buf[1024];

        if (NameFromLock(ap->wa_Lock, buf, sizeof(buf)))
        {
            AddPart(buf, ap->wa_Name, sizeof(buf));
            open_path_in_tab(buf);
        }
    }

    return 0;
}

static struct Hook AppMsgHook =
{
    { NULL, NULL },
    (HOOKFUNC)AppMsgFunc,
    NULL,
    NULL
};

int main(void)
{
    if (!IExec)
        return 0;

    if (!open_libraries())
    {
        close_libraries();
        return 0;
    }

    tab_count = 0;
    tabs[0].page = create_editor_page(&tabs[0].editor);
    if (!tabs[0].page || !tabs[0].editor)
    {
        close_libraries();
        return 0;
    }
    tabs[0].path[0] = '\0';
    tab_count = 1;
    update_tab_title(0);
    refresh_titles();

    app = ApplicationObject,
        MUIA_Application_Title, (IPTR)"AmiWriterMUI",
        MUIA_Application_Version, (IPTR)"$VER: AmiWriterMUI 0.0.1",
        MUIA_Application_Base, (IPTR)"AMIWRITER",
        MUIA_Application_Menustrip, (IPTR)MUI_MakeObject(MUIO_MenustripNM, menuBar, MUIO_MenustripNM_CommandKeyCheck),
        SubWindow, window = WindowObject,
            MUIA_Window_Title, (IPTR)"AmiWriterMUI",
            MUIA_Window_ID, MAKE_ID('A','W','M','U'),
            MUIA_Window_AppWindow, TRUE,
            WindowContents, VGroup,
                Child, HGroup,
                    Child, btn_new = SimpleButton("New"),
                    Child, btn_open = SimpleButton("Open"),
                    Child, btn_save = SimpleButton("Save"),
                    Child, btn_copy = SimpleButton("Copy"),
                    Child, btn_paste = SimpleButton("Paste"),
                    Child, btn_undo = SimpleButton("Undo"),
                    Child, hist_pop = PopobjectObject,
                        MUIA_Popstring_String, hist_string = StringObject,
                            MUIA_String_Contents, (IPTR)"",
                            MUIA_String_Accept, (IPTR)"",
                        End,
                        MUIA_Popstring_Button, PopButton(MUII_PopUp),
                        MUIA_Popobject_Light, FALSE,
                        MUIA_Popobject_Object, hist_list = ListObject,
                            InputListFrame,
                            MUIA_List_Input, TRUE,
                            MUIA_List_ConstructHook, MUIV_List_ConstructHook_String,
                            MUIA_List_DestructHook, MUIV_List_DestructHook_String,
                        End,
                    End,
                End,
                Child, register_group = RegisterObject,
                    MUIA_Register_Titles, tab_titles,
                    Child, tabs[0].page,
                End,
                Child, status_text = TextObject,
                    MUIA_Text_Contents, (IPTR)"Ready.",
                    MUIA_Background, (IPTR)get_theme()->background,
                End,
            End,
        End,
    End;

    if (!app)
    {
        close_libraries();
        return 0;
    }

    DoMethod(window, MUIM_Notify, MUIA_Window_CloseRequest, TRUE,
        app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);

    DoMethod(register_group, MUIM_Notify, MUIA_AppMessage, MUIV_EveryTime,
        register_group, 3, MUIM_CallHook, &AppMsgHook, MUIV_TriggerValue);
    set(app, MUIA_Application_DropObject, register_group);

    DoMethod(btn_new, MUIM_Notify, MUIA_Pressed, FALSE,
        app, 2, MUIM_Application_ReturnID, MEN_NEW_TAB);
    DoMethod(btn_open, MUIM_Notify, MUIA_Pressed, FALSE,
        app, 2, MUIM_Application_ReturnID, MEN_OPEN);
    DoMethod(btn_save, MUIM_Notify, MUIA_Pressed, FALSE,
        app, 2, MUIM_Application_ReturnID, MEN_SAVE);
    DoMethod(btn_copy, MUIM_Notify, MUIA_Pressed, FALSE,
        app, 2, MUIM_Application_ReturnID, MEN_COPY);
    DoMethod(btn_paste, MUIM_Notify, MUIA_Pressed, FALSE,
        app, 2, MUIM_Application_ReturnID, MEN_PASTE);
    DoMethod(btn_undo, MUIM_Notify, MUIA_Pressed, FALSE,
        app, 2, MUIM_Application_ReturnID, MEN_UNDO);

    DoMethod(hist_list, MUIM_Notify, MUIA_List_DoubleClick, TRUE,
        hist_pop, 2, MUIM_Popstring_Close, TRUE);

    DoMethod(app, MUIM_Notify, MUIA_Application_MenuAction, MEN_NEW_TAB,
        app, 2, MUIM_Application_ReturnID, MEN_NEW_TAB);
    DoMethod(app, MUIM_Notify, MUIA_Application_MenuAction, MEN_OPEN,
        app, 2, MUIM_Application_ReturnID, MEN_OPEN);
    DoMethod(app, MUIM_Notify, MUIA_Application_MenuAction, MEN_SAVE,
        app, 2, MUIM_Application_ReturnID, MEN_SAVE);
    DoMethod(app, MUIM_Notify, MUIA_Application_MenuAction, MEN_CLOSE_TAB,
        app, 2, MUIM_Application_ReturnID, MEN_CLOSE_TAB);
    DoMethod(app, MUIM_Notify, MUIA_Application_MenuAction, MEN_QUIT,
        app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    DoMethod(app, MUIM_Notify, MUIA_Application_MenuAction, MEN_COPY,
        app, 2, MUIM_Application_ReturnID, MEN_COPY);
    DoMethod(app, MUIM_Notify, MUIA_Application_MenuAction, MEN_PASTE,
        app, 2, MUIM_Application_ReturnID, MEN_PASTE);
    DoMethod(app, MUIM_Notify, MUIA_Application_MenuAction, MEN_UNDO,
        app, 2, MUIM_Application_ReturnID, MEN_UNDO);
    DoMethod(app, MUIM_Notify, MUIA_Application_MenuAction, MEN_RECOLOR,
        app, 2, MUIM_Application_ReturnID, MEN_RECOLOR);
    DoMethod(app, MUIM_Notify, MUIA_Application_MenuAction, MEN_THEME_DARK,
        app, 2, MUIM_Application_ReturnID, MEN_THEME_DARK);
    DoMethod(app, MUIM_Notify, MUIA_Application_MenuAction, MEN_THEME_LIGHT,
        app, 2, MUIM_Application_ReturnID, MEN_THEME_LIGHT);
    DoMethod(app, MUIM_Notify, MUIA_Application_MenuAction, MEN_THEME_SOLAR,
        app, 2, MUIM_Application_ReturnID, MEN_THEME_SOLAR);

    set(window, MUIA_Window_Open, TRUE);

    update_status("Ready.");

    apply_theme(current_theme, FALSE);
    update_history_label(NULL);

    ULONG sigs = 0;
    LONG last_id = 0;
    LONG id;
    while ((id = (LONG)DoMethod(app, MUIM_Application_NewInput, &sigs)) != MUIV_Application_ReturnID_Quit)
    {
        if ((id == MEN_OPEN || id == MEN_SAVE || id == MEN_PASTE || id == MEN_RECOLOR ||
             id == MEN_THEME_DARK || id == MEN_THEME_LIGHT || id == MEN_THEME_SOLAR) &&
            id == last_id && sigs == 0)
        {
            last_id = 0;
            continue;
        }
        last_id = id;

        if (id == MEN_NEW_TAB)
        {
            add_tab(NULL);
            update_status("New tab");
        }
        else if (id == MEN_OPEN)
        {
            char path[1024];
            if (pick_file("Open file", FALSE, path, sizeof(path)))
            {
                if (open_path_in_tab(path))
                {
                    update_status("Loaded file");
                }
                else
                    update_status("Failed to load file");
            }
            else
            {
                update_status("Open cancelled");
            }
        }
        else if (id == MEN_SAVE)
        {
            char path[1024];
            struct Tab *tab = get_active_tab();
            if (tab && pick_file("Save file", TRUE, path, sizeof(path)))
            {
                if (save_file_from_tab(tab, path))
                    update_status("Saved file");
                else
                    update_status("Failed to save file");
            }
            else
            {
                update_status("Save cancelled");
            }
        }
        else if (id == MEN_CLOSE_TAB)
        {
            close_tab(get_active_tab_index());
            update_status("Closed tab");
        }
        else if (id == MEN_COPY || id == MEN_PASTE || id == MEN_UNDO)
        {
            APTR ed = get_active_editor();
            if (ed)
            {
                if (id == MEN_COPY)
                {
                    capture_selection_to_history(ed);
                    DoMethod(ed, MUIM_TextEditor_ARexxCmd, (IPTR)"Copy");
                }
                else if (id == MEN_PASTE)
                    DoMethod(ed, MUIM_TextEditor_ARexxCmd, (IPTR)"Paste");
                else
                    DoMethod(ed, MUIM_TextEditor_ARexxCmd, (IPTR)"Undo");
            }
        }
        else if (id == MEN_RECOLOR)
        {
            APTR ed = get_active_editor();
            if (ed)
                apply_syntax_colors(ed);
            update_status("Recolored");
        }
        else if (id == MEN_THEME_DARK || id == MEN_THEME_LIGHT || id == MEN_THEME_SOLAR)
        {
            if (id == MEN_THEME_DARK)
                apply_theme(0, FALSE);
            else if (id == MEN_THEME_LIGHT)
                apply_theme(1, FALSE);
            else
                apply_theme(2, FALSE);
            APTR ed = get_active_editor();
            if (ed)
                apply_syntax_colors(ed);
            update_status("Theme updated");
        }

        if (hist_list)
        {
            static LONG last_history_pick = -1;
            LONG active = -1;
            get(hist_list, MUIA_List_Active, &active);
            if (active >= 0 && active != last_history_pick)
            {
                if (active < history_count && history_full[active])
                {
                    APTR ed = get_active_editor();
                    if (ed)
                    {
                        DoMethod(ed, MUIM_TextEditor_InsertText, (IPTR)history_full[active], MUIV_TextEditor_InsertText_Cursor);
                        update_history_label(history_full[active]);
                    }
                    DoMethod(hist_list, MUIM_List_Select, active, MUIV_List_Select_Off, NULL);
                    set(hist_list, MUIA_List_Active, MUIV_List_Active_Off);
                    last_history_pick = -1;
                }
            }
        }

        if (sigs)
        {
            sigs = Wait(sigs | SIGBREAKF_CTRL_C);
            if (sigs & SIGBREAKF_CTRL_C)
                break;
        }
    }

    set(window, MUIA_Window_Open, FALSE);
    DoMethod(app, OM_DISPOSE);

    close_libraries();
    return 0;
}
