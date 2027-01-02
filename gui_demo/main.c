/*
 * Workbench 3 resident catalogue test client. GadTools borrows the list
 * and its strings until detached. The session borrows the open pack.
 */
#include <stdio.h>
#include <string.h>
#include <exec/lists.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <proto/dos.h>
#include "search_v2.h"
#include "memory.h"

/* vbcc startup accepts both WBStartup and Shell launches. */
char __stdiowin[] = "NIL:";
long __stack = 32768;

enum { PACK, LOAD, QUERY, FIND, CLEAR, MODE, LIMIT, RESULTS, PREV, NEXT,
       ARCHIVE, DETAIL, STATUS, TIMES, GAD_COUNT };
static STRPTR packs[] = {"Games","GamesBeta","Demos","DemosBeta","Magazines",NULL};
static STRPTR modes[] = {"Contains","Starts with","Exact",NULL};
static WHDF_SearchMode methods[] = {WHDF_SEARCH_CONTAINS,
    WHDF_SEARCH_STARTS_WITH, WHDF_SEARCH_EXACT};
static STRPTR limits[] = {"20","40","80","160","360","720","1440","All",NULL};
static ULONG maximum[] = {20,40,80,160,360,720,1440,~0UL};
static UWORD pack, mode, limit = 2;
static struct Window *win;
static struct Gadget *gad[GAD_COUNT], *head, *last;
static struct TextAttr font = {"topaz.font",8,0,0};
static struct List labels;
static WHDF_CatalogueV2 *cat;
static WHDF_SearchV2Session *session;
static WHDF_CatalogueV2TitleView title;
static ULONG variant, total, shown, load_ms, search_ms, list_ms;
static char path[64], status[100], times[100], detail[100];
static unsigned char decoded[1024];

struct Row {
    struct Node node;
    ULONG index;
    char name[1];
};

/* Wall time at DOS tick resolution, including the final gadget update. */
static ULONG now(void)
{
    struct DateStamp d;
    DateStamp(&d);
    return (d.ds_Days * 1440UL + d.ds_Minute) * 60000UL + d.ds_Tick * 20UL;
}

static void report(const char *message)
{
    sprintf(status, "%s | %lu matches, %lu shown | %s",
            cat ? packs[pack] : "No pack", total, shown, message);
    sprintf(times, "Load %lu ms   Search %lu ms   List %lu ms",
            load_ms, search_ms, list_ms);
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    sprintf(times + strlen(times), "  Heap %lu B", (ULONG)whdf_mem_stats().live_bytes);
#endif
    GT_SetGadgetAttrs(gad[STATUS],win,NULL,GTTX_Text,status,TAG_DONE);
    GT_SetGadgetAttrs(gad[TIMES],win,NULL,GTTX_Text,times,TAG_DONE);
}

/* Disconnect before freeing any node, including on partial builds. */
static void reset_rows(void)
{
    struct Node *node;
    GT_SetGadgetAttrs(gad[RESULTS],win,NULL,GTLV_Labels,~0UL,TAG_DONE);
    while ((node = RemHead(&labels)) != NULL)
        whdf_free(node);
    shown = total = title.variant_count = 0;
    GT_SetGadgetAttrs(gad[ARCHIVE],win,NULL,GTST_String,"",TAG_DONE);
    GT_SetGadgetAttrs(gad[DETAIL],win,NULL,GTTX_Text,"",TAG_DONE);
}

/* Fetch only the requested prefix, preserving the reader's ordinals. */
static WHDF_CatalogueCode populate(void)
{
    WHDF_SearchContinuation cursor;
    WHDF_SearchRow page[20];
    WHDF_CatalogueCode code = whdf_search_v2_continue_first(session,&cursor);
    ULONG target = total < maximum[limit] ? total : maximum[limit];
    while (code == WHDF_CAT_OK && shown < target) {
        size_t i, count, length;
        ULONG left = target - shown;
        code = whdf_search_v2_page(session,&cursor,page,left < 20 ? left : 20,&count);
        if (code != WHDF_CAT_OK)
            return code;
        if (!count)
            return WHDF_CAT_FORMAT;
        for (i = 0; i < count; ++i) {
            struct Row *row;
            code = whdf_catalogue_v2_display(cat,page[i].title_index,
                                            decoded,sizeof(decoded),&length);
            if (code != WHDF_CAT_OK)
                return code;
            row = whdf_malloc(sizeof(*row) + length);
            if (!row)
                return WHDF_CAT_MEMORY;
            row->index = page[i].title_index;
            row->node.ln_Name = row->name;
            memcpy(row->name,decoded,length + 1);
            AddTail(&labels,&row->node);
            ++shown;
        }
    }
    return code;
}

/* count independently of the display limit. Keep a usable partial list
 * on exhaustion so the user can retry with a smaller limit. */
static void search(void)
{
    WHDF_CatalogueCode code;
    ULONG start;
    STRPTR query = ((struct StringInfo *)gad[QUERY]->SpecialInfo)->Buffer;
    if (!session) {
        report("Choose a pack and Load");
        return;
    }
    reset_rows();
    search_ms = list_ms = 0;
    report("Searching...");
    start = now();
    code = whdf_search_v2_query(session,methods[mode],(unsigned char *)query,
                                strlen(query),&total);
    search_ms = now() - start;
    if (code != WHDF_CAT_OK) {
        report("Search failed - check text");
        return;
    }
    report("Building list...");
    start = now();
    code = populate();
    GT_SetGadgetAttrs(gad[RESULTS],win,NULL,GTLV_Labels,&labels,
                      GTLV_Top,0,GTLV_Selected,0xffffUL,TAG_DONE);
    list_ms = now() - start;
    if (code == WHDF_CAT_MEMORY)
        report("Low memory - reduce limit");
    else
        report(code == WHDF_CAT_OK ? "Ready" : "Incomplete - read error");
}

static void unload(void)
{
    reset_rows();
    whdf_search_v2_close(&session);
    whdf_catalogue_v2_close(&cat);
}

/* Release the old pack before trying the next one on small machines. */
static void load_pack(void)
{
    WHDF_SearchOptions options = {0};
    WHDF_CatalogueCode code;
    ULONG start;
    unload();
    load_ms = search_ms = list_ms = 0;
    sprintf(path,"PROGDIR:%s.v2.cat",packs[pack]);
    report(path);
    /* Retain one 20-ordinal page, even when All is requested. */
    options.cache_budget = 80;
    start = now();
    code = whdf_catalogue_v2_open(path,&cat);
    if (code == WHDF_CAT_OK)
        code = whdf_search_v2_open(cat,&options,&session);
    load_ms = now() - start;
    if (code != WHDF_CAT_OK) {
        whdf_catalogue_v2_close(&cat);
        sprintf(detail,"Cannot load %s (error %d)",packs[pack],(int)code);
        report(code == WHDF_CAT_MEMORY ? "Insufficient memory" : detail);
        return;
    }
    search();
}

/* Variant indexes are absolute in the archive decoder. */
static void inspect(void)
{
    WHDF_CatalogueV2VariantView v;
    WHDF_CatalogueV2ExtensionView ext;
    size_t length;
    ULONG index = title.first_variant + variant;
    if (whdf_catalogue_v2_variant(cat,index,&v) != WHDF_CAT_OK ||
        whdf_catalogue_v2_archive_name(cat,title.title_index,index,decoded,
                                       sizeof(decoded),&length) != WHDF_CAT_OK) {
        GT_SetGadgetAttrs(gad[ARCHIVE],win,NULL,GTST_String,"",TAG_DONE);
        GT_SetGadgetAttrs(gad[DETAIL],win,NULL,GTTX_Text,"Archive decode failed",TAG_DONE);
        return;
    }
    GT_SetGadgetAttrs(gad[ARCHIVE],win,NULL,GTST_String,decoded,TAG_DONE);
    sprintf(detail,"Variant %lu/%lu  %lu bytes  Lang $%04x  Version ID %u",
            variant+1,title.variant_count,v.size,v.language_mask,v.version_index);
    if (v.version_index == WHDF_CAT_MISSING16)
        strcpy(strrchr(detail,32)+1,"-");
    if (v.extension_offset != ~0UL &&
        whdf_catalogue_v2_extension(cat,v.extension_offset,&ext) == WHDF_CAT_OK)
        sprintf(detail + strlen(detail),"  HW %u",ext.resolved_platform);
    GT_SetGadgetAttrs(gad[DETAIL],win,NULL,GTTX_Text,detail,TAG_DONE);
}

/* Only handle explicit user actions. Copy the message before replying. */
static void run(void)
{
    struct IntuiMessage *msg;
    report("Choose a pack and Load");
    while (1) {
        WaitPort(win->UserPort);
        while ((msg = GT_GetIMsg(win->UserPort)) != NULL) {
            ULONG event = msg->Class;
            UWORD code = msg->Code;
            struct Gadget *g = msg->IAddress;
            GT_ReplyIMsg(msg);
            if (event == IDCMP_CLOSEWINDOW)
                return;
            if (event == IDCMP_REFRESHWINDOW) {
                GT_BeginRefresh(win);
                GT_EndRefresh(win,TRUE);
                continue;
            }
            if (event != IDCMP_GADGETUP)
                continue;
            switch (g->GadgetID) {
            case PACK:
                pack = code;
                load_pack();
                break;
            case LOAD: load_pack(); break;
            case MODE: mode = code; break;
            case LIMIT: limit = code; search(); break;
            case CLEAR:
                GT_SetGadgetAttrs(gad[QUERY],win,NULL,GTST_String,"",TAG_DONE);
                search();
                break;
            case FIND:
            case QUERY: search(); break;
            case RESULTS: {
                struct Row *row = (struct Row *)labels.lh_Head;
                if (code >= shown)
                    break;
                while (code--)
                    row = (struct Row *)row->node.ln_Succ;
                if (whdf_catalogue_v2_title(cat,row->index,&title) == WHDF_CAT_OK) {
                    variant = 0;
                    inspect();
                }
                break;
            }
            case PREV:
                if (variant) {
                    --variant;
                    inspect();
                }
                break;
            case NEXT:
                if (variant + 1 < title.variant_count) {
                    ++variant;
                    inspect();
                }
                break;
            }
        }
    }
}

/* One fixed Topaz layout for a standard 640x200 Workbench. */
static int layout(struct Screen *screen, APTR visual)
{
    struct NewGadget ng = {0};
    int top = screen->WBorTop + screen->Font->ta_YSize + 5;
    ng.ng_TextAttr = &font;
    ng.ng_VisualInfo = visual;
    last = CreateContext(&head);
    if (!last)
        return 0;
#define ADD(id,kind,x,y,w,h,label,...) \
    ng.ng_LeftEdge = x; ng.ng_TopEdge = top + y; \
    ng.ng_Width = w; ng.ng_Height = h; ng.ng_GadgetID = id; \
    ng.ng_GadgetText = label; \
    gad[id] = last = CreateGadget(kind,last,&ng,__VA_ARGS__,TAG_DONE); \
    if (!last) return 0

    ADD(PACK,CYCLE_KIND,10,0,156,14,NULL,GTCY_Labels,packs);
    ADD(LOAD,BUTTON_KIND,172,0,60,14,"Load",TAG_IGNORE,0);
    ADD(MODE,CYCLE_KIND,240,0,148,14,NULL,GTCY_Labels,modes);
    ADD(LIMIT,CYCLE_KIND,500,0,106,14,"Show",GTCY_Labels,limits,GTCY_Active,2);
    ADD(QUERY,STRING_KIND,62,20,372,12,"Title",GTST_MaxChars,255);
    ADD(FIND,BUTTON_KIND,444,19,80,14,"Search",TAG_IGNORE,0);
    ADD(CLEAR,BUTTON_KIND,530,19,76,14,"Clear",TAG_IGNORE,0);
    ADD(RESULTS,LISTVIEW_KIND,10,37,596,72,NULL,GTLV_Labels,&labels,
        GTLV_ShowSelected,NULL);
    ADD(PREV,BUTTON_KIND,10,112,40,14,"<",TAG_IGNORE,0);
    ADD(NEXT,BUTTON_KIND,56,112,40,14,">",TAG_IGNORE,0);
    ADD(DETAIL,TEXT_KIND,104,115,502,10,NULL,GTTX_Text,"");
    ADD(ARCHIVE,STRING_KIND,12,132,592,12,NULL,GTST_MaxChars,1024);
    ADD(STATUS,TEXT_KIND,10,150,596,10,NULL,GTTX_Text,"");
    ADD(TIMES,TEXT_KIND,10,161,596,10,NULL,GTTX_Text,"");
#undef ADD
    win = OpenWindowTags(NULL,WA_PubScreen,screen,WA_Title,"WHDFetch V2 - Database test",
        WA_Width,618,WA_Height,top+175+screen->WBorBottom,
        WA_DragBar,TRUE,WA_CloseGadget,TRUE,WA_DepthGadget,TRUE,
        WA_Activate,TRUE,WA_SmartRefresh,TRUE,WA_Gadgets,head,
        WA_IDCMP,IDCMP_CLOSEWINDOW|BUTTONIDCMP|CYCLEIDCMP|STRINGIDCMP|
                 LISTVIEWIDCMP|IDCMP_REFRESHWINDOW,TAG_DONE);
    if (!win)
        return 0;
    GT_RefreshWindow(win,NULL);
    return 1;
}

int main(void)
{
    struct Screen *screen = LockPubScreen(NULL);
    APTR visual;
    int result = 20;
    if (!screen)
        return result;
    labels.lh_Head = (struct Node *)&labels.lh_Tail;
    labels.lh_TailPred = (struct Node *)&labels.lh_Head;
    visual = GetVisualInfo(screen,TAG_DONE);
    if (visual && layout(screen,visual)) {
        run();
        unload();
        CloseWindow(win);
        result = 0;
    }
    FreeGadgets(head);
    if (visual)
        FreeVisualInfo(visual);
    UnlockPubScreen(NULL,screen);
#if WHDF_MEMDEBUG || WHDF_MEMPROFILE
    if (whdf_mem_stats().live_blocks)
        result = 20;
#endif
    return result;
}
