#ifndef UNICODE
#define UNICODE
#endif
#define _UNICODE
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "gradelab.h"

#ifndef EM_SETCUEBANNER
#define EM_SETCUEBANNER (0x1500 + 1)
#endif

enum {
    SEARCH = 100, FIND, ADD_STUDENT, DELETE_STUDENT, STATS, AGENT,
    RANK_LIST, COURSE_LIST, SCORE, SAVE_SCORE, NEW_COURSE, ADD_COURSE
};

static HWND app, title, subtitle, search_edit, find_button, create_button, delete_button;
static HWND stats_button, agent_button, ranking_label, ranking_list, detail_label, course_list;
static HWND score_edit, save_button, name_edit, add_course_button, footer;
static HFONT normal_font, title_font, label_font;
static HBRUSH page, banner;
static int selected_student = -1;
static int selected_course = -1;
static int statistics_view;
static const wchar_t *const grades[] = {L"挂科", L"良好", L"优秀"};

static void wide_text(const char *text, wchar_t *out, int size) {
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, out, size))
        *out = L'\0';
}

static int as_utf8(const wchar_t *text, char *out, int size) {
    return WideCharToMultiByte(CP_UTF8, 0, text, -1, out, size, NULL, NULL);
}

static void status(const wchar_t *text) {
    SetWindowTextW(footer, text);
}

static void save_error(void) {
    status(save_conflict ? L"数据已被其他窗口或手机更新。请重开图形界面，再重新录入。" :
           L"保存失败，请检查数据文件是否可写。");
}

static HWND control(const wchar_t *kind, const wchar_t *text, DWORD style, int id) {
    HWND window = CreateWindowExW(0, kind, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0,
                                  app, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(window, WM_SETFONT, (WPARAM)normal_font, FALSE);
    return window;
}

static HWND edit_box(int id, int limit, const wchar_t *hint) {
    HWND edit = control(L"EDIT", L"", WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, id);
    SendMessageW(edit, EM_SETLIMITTEXT, limit, 0);
    SendMessageW(edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(8, 8));
    SendMessageW(edit, EM_SETCUEBANNER, TRUE, (LPARAM)hint);
    return edit;
}

static HWND table(int id) {
    HWND list = control(WC_LISTVIEWW, L"", WS_TABSTOP | WS_BORDER | LVS_REPORT |
                        LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER, id);
    ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER |
                                    LVS_EX_LABELTIP);
    ListView_SetBkColor(list, RGB(255, 255, 255));
    ListView_SetTextBkColor(list, RGB(255, 255, 255));
    ListView_SetTextColor(list, RGB(27, 43, 63));
    return list;
}

static void column(HWND list, int index, const wchar_t *caption, int width, int right) {
    LVCOLUMNW item = {0};
    item.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
    item.pszText = (wchar_t *)caption;
    item.cx = width;
    item.fmt = right ? LVCFMT_RIGHT : LVCFMT_LEFT;
    ListView_InsertColumn(list, index, &item);
}

static void row(HWND list, int index, const wchar_t *name, LPARAM key) {
    LVITEMW item = {0};
    item.mask = LVIF_TEXT | LVIF_PARAM;
    item.iItem = index;
    item.pszText = (wchar_t *)name;
    item.lParam = key;
    ListView_InsertItem(list, &item);
}

static void cell(HWND list, int i, int j, const wchar_t *text) {
    ListView_SetItemText(list, i, j, (wchar_t *)text);
}

static void number(HWND list, int i, int j, int n) {
    wchar_t text[24];
    swprintf(text, 24, L"%d", n);
    cell(list, i, j, text);
}

static void fill_ranking(void) {
    static Student sorted[MAX_STUDENTS];
    int i, rows = count < 30 ? count : 30;
    wchar_t header[100];
    memcpy(sorted, students, (size_t)count * sizeof(Student));
    qsort(sorted, (size_t)count, sizeof(Student), compare_total);
    ListView_DeleteAllItems(ranking_list);
    for (i = 0; i < rows; ++i) {
        wchar_t id[ID_LEN], rank[16];
        wide_text(sorted[i].id, id, ID_LEN);
        swprintf(rank, 16, L"%02d", i + 1);
        row(ranking_list, i, rank, find_student(sorted[i].id));
        cell(ranking_list, i, 1, id);
        number(ranking_list, i, 2, total_score(&sorted[i]));
    }
    swprintf(header, 100, L"总分排名 · 前 %d 名 / 共 %d 人", rows, count);
    SetWindowTextW(ranking_label, header);
}

static void fill_details(void) {
    int i;
    wchar_t header[120] = L"成绩明细";
    ListView_DeleteAllItems(course_list);
    while (ListView_DeleteColumn(course_list, 0)) {}
    column(course_list, 0, L"科目", 154, 0);
    if (statistics_view) {
        CourseStats stats[MAX_COURSES];
        long sum;
        int warning;
        collect_statistics(stats, &sum, &warning);
        column(course_list, 1, L"均分", 65, 1);
        column(course_list, 2, L"挂科", 57, 1);
        column(course_list, 3, L"良好", 57, 1);
        column(course_list, 4, L"优秀", 57, 1);
        column(course_list, 5, L"待录", 57, 1);
        swprintf(header, 120, L"课程统计 · 人均 %.2f / %d · 挂科 %d 人",
                 count ? (double)sum / count : 0.0, 100 * course_count, warning);
        for (i = 0; i < course_count; ++i) {
            wchar_t name[COURSE_NAME_LEN], average[24] = L"—";
            int graded = count - stats[i].missing;
            wide_text(courses[i], name, COURSE_NAME_LEN);
            if (graded) swprintf(average, 24, L"%.2f", (double)stats[i].sum / graded);
            row(course_list, i, name, i);
            cell(course_list, i, 1, average);
            number(course_list, i, 2, stats[i].levels[FAILED]);
            number(course_list, i, 3, stats[i].levels[GOOD]);
            number(course_list, i, 4, stats[i].levels[EXCELLENT]);
            number(course_list, i, 5, stats[i].missing);
        }
    } else {
        column(course_list, 1, L"分数", 92, 1);
        column(course_list, 2, L"等级", 96, 0);
        if (selected_student >= 0) {
            const Student *student = &students[selected_student];
            wchar_t id[ID_LEN];
            wide_text(student->id, id, ID_LEN);
            swprintf(header, 120, L"%ls · 总分 %d / %d", id, total_score(student), 100 * course_count);
            for (i = 0; i < course_count; ++i) {
                wchar_t name[COURSE_NAME_LEN];
                wide_text(courses[i], name, COURSE_NAME_LEN);
                row(course_list, i, name, i);
                if (student->scores[i] == SCORE_MISSING) {
                    cell(course_list, i, 1, L"—");
                    cell(course_list, i, 2, L"待录入");
                } else {
                    number(course_list, i, 1, student->scores[i]);
                    cell(course_list, i, 2, grades[grade_level(student->scores[i])]);
                }
            }
        }
    }
    SetWindowTextW(detail_label, header);
    selected_course = -1;
    SetWindowTextW(score_edit, L"");
    EnableWindow(score_edit, FALSE);
    EnableWindow(save_button, FALSE);
    EnableWindow(delete_button, !statistics_view && selected_student >= 0);
}

static void show_student(int position) {
    selected_student = position;
    statistics_view = 0;
    SetWindowTextW(stats_button, L"课程统计");
    fill_details();
}

static void choose_course(int position) {
    wchar_t value[24] = L"";
    int score = students[selected_student].scores[position];
    selected_course = position;
    if (score != SCORE_MISSING) swprintf(value, 24, L"%d", score);
    SetWindowTextW(score_edit, value);
    EnableWindow(score_edit, TRUE);
    EnableWindow(save_button, TRUE);
}

static void find_or_add(int add) {
    wchar_t text[ID_LEN];
    char id[ID_LEN];
    GetWindowTextW(search_edit, text, ID_LEN);
    if (!as_utf8(text, id, ID_LEN) || !valid_code(id)) {
        status(L"请输入学号，只使用英文字母、数字、连字符或下划线。");
        return;
    }
    int pos = find_student(id);
    if (!add) {
        if (pos < 0) status(L"未找到该学号。");
        else { show_student(pos); status(L"已找到学生。点选一门课即可录入或修改分数。"); }
        return;
    }
    if (pos >= 0) { status(L"学号已存在。"); return; }
    if (count == MAX_STUDENTS) { status(L"容量已满。"); return; }
    strcpy(students[count].id, id);
    for (pos = 0; pos < course_count; ++pos) students[count].scores[pos] = SCORE_MISSING;
    ++count;
    if (!save_data()) {
        --count;
        save_error();
        return;
    }
    fill_ranking();
    show_student(count - 1);
    status(L"已新增学生。请点选科目录入成绩。");
}

static void save_score(void) {
    wchar_t text[12];
    char utf8[24];
    int old, score = SCORE_MISSING, position = selected_course;
    if (selected_student < 0 || position < 0 || statistics_view) return;
    GetWindowTextW(score_edit, text, 12);
    if (*text && (!as_utf8(text, utf8, 24) || !parse_int(utf8, 0, 100, &score))) {
        status(L"分数须为 0–100 的整数。留空可恢复为待录入。");
        return;
    }
    old = students[selected_student].scores[position];
    students[selected_student].scores[position] = score;
    if (!save_data()) {
        students[selected_student].scores[position] = old;
        save_error();
        return;
    }
    fill_ranking();
    fill_details();
    ListView_SetItemState(course_list, position, LVIS_SELECTED | LVIS_FOCUSED,
                          LVIS_SELECTED | LVIS_FOCUSED);
    ListView_EnsureVisible(course_list, position, FALSE);
    status(L"已保存成绩，并更新总分排名。");
}

static void add_course(void) {
    wchar_t name[COURSE_NAME_LEN];
    char utf8[COURSE_NAME_LEN];
    GetWindowTextW(name_edit, name, COURSE_NAME_LEN);
    int result = as_utf8(name, utf8, COURSE_NAME_LEN) ? append_course(utf8) : 0;
    if (result <= 0) {
        if (result < 0) save_error();
        else status(L"科目名无效、重复或科目已达 32 门。名称请勿使用逗号、引号或反斜线。");
        return;
    }
    SetWindowTextW(name_edit, L"");
    fill_details();
    if (!statistics_view && selected_student >= 0)
        ListView_EnsureVisible(course_list, course_count - 1, FALSE);
    status(L"已新增科目并保存。学生的该科成绩均为待录入。");
}

static void run_agent(void) {
    wchar_t path[1024], args[1150];
    wide_text(data_file, path, 1024);
    swprintf(args, 1150, L"-X utf8 -i ai_agent.py \"%ls\"", path);
    HINSTANCE started = ShellExecuteW(app, L"open", L"python.exe", args, NULL, SW_SHOWNORMAL);
    status((INT_PTR)started > 32 ? L"Agent 已启动。模型报告显示在单独的窗口中。" :
           L"无法启动 Python，请检查安装和 PATH 设置。");
}

static void layout(int w, int h) {
    int left = w * 34 / 100, right_x = left + 42;
    int right = w - right_x - 24, list_top = 158, list_height = h - 306;
    MoveWindow(title, 24, 14, w - 48, 32, TRUE);
    MoveWindow(subtitle, 25, 49, w - 50, 23, TRUE);
    MoveWindow(search_edit, 24, 91, 157, 31, TRUE);
    MoveWindow(find_button, 190, 91, 70, 31, TRUE);
    MoveWindow(create_button, 268, 91, 92, 31, TRUE);
    MoveWindow(delete_button, 368, 91, 92, 31, TRUE);
    MoveWindow(stats_button, w - 232, 91, 98, 31, TRUE);
    MoveWindow(agent_button, w - 126, 91, 102, 31, TRUE);
    MoveWindow(ranking_label, 24, 132, left, 23, TRUE);
    MoveWindow(detail_label, right_x, 132, right, 23, TRUE);
    MoveWindow(ranking_list, 24, list_top, left, list_height, TRUE);
    MoveWindow(course_list, right_x, list_top, right, list_height, TRUE);
    ListView_SetColumnWidth(ranking_list, 1, left - 146);
    if (statistics_view) ListView_SetColumnWidth(course_list, 0, right - 315);
    else ListView_SetColumnWidth(course_list, 0, right - 216);
    MoveWindow(score_edit, right_x, h - 133, right - 114, 30, TRUE);
    MoveWindow(save_button, w - 128, h - 133, 104, 30, TRUE);
    MoveWindow(name_edit, right_x, h - 93, right - 114, 30, TRUE);
    MoveWindow(add_course_button, w - 128, h - 93, 104, 30, TRUE);
    MoveWindow(footer, 24, h - 43, w - 48, 27, TRUE);
}

static void update_layout(void) {
    RECT rect;
    GetClientRect(app, &rect);
    layout(rect.right, rect.bottom);
}

static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    switch (message) {
    case WM_CREATE:
        app = window;
        title = control(L"STATIC", L"广州大学 · 学生成绩管理", SS_NOPREFIX, 0);
        subtitle = control(L"STATIC", L"按总分浏览学生，点击科目录入成绩。单科满分 100 分。", SS_NOPREFIX, 0);
        SendMessageW(title, WM_SETFONT, (WPARAM)title_font, FALSE);
        search_edit = edit_box(SEARCH, ID_LEN - 1, L"输入学号");
        find_button = control(L"BUTTON", L"查询", WS_TABSTOP, FIND);
        create_button = control(L"BUTTON", L"新增学生", WS_TABSTOP, ADD_STUDENT);
        delete_button = control(L"BUTTON", L"删除学生", WS_TABSTOP, DELETE_STUDENT);
        stats_button = control(L"BUTTON", L"课程统计", WS_TABSTOP, STATS);
        agent_button = control(L"BUTTON", L"Agent 分析", WS_TABSTOP, AGENT);
        ranking_label = control(L"STATIC", L"总分排名", SS_NOPREFIX, 0);
        detail_label = control(L"STATIC", L"成绩明细", SS_NOPREFIX, 0);
        SendMessageW(ranking_label, WM_SETFONT, (WPARAM)label_font, FALSE);
        SendMessageW(detail_label, WM_SETFONT, (WPARAM)label_font, FALSE);
        ranking_list = table(RANK_LIST);
        column(ranking_list, 0, L"名次", 65, 0);
        column(ranking_list, 1, L"学号", 115, 0);
        column(ranking_list, 2, L"总分", 58, 1);
        course_list = table(COURSE_LIST);
        score_edit = edit_box(SCORE, 8, L"选中科目后输入 0–100，留空为待录入");
        save_button = control(L"BUTTON", L"保存单科", WS_TABSTOP, SAVE_SCORE);
        name_edit = edit_box(NEW_COURSE, 20, L"输入新科目名称");
        add_course_button = control(L"BUTTON", L"新增科目", WS_TABSTOP, ADD_COURSE);
        footer = control(L"STATIC", L"", SS_NOPREFIX, 0);
        fill_ranking();
        if (count) {
            ListView_SetItemState(ranking_list, 0, LVIS_SELECTED, LVIS_SELECTED);
        } else fill_details();
        status(L"选择榜单中的学生，或在上方输入学号查询。");
        return 0;
    case WM_SIZE:
        if (footer && wp != SIZE_MINIMIZED) layout(LOWORD(lp), HIWORD(lp));
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *sizes = (MINMAXINFO *)lp;
        sizes->ptMinTrackSize.x = 820;
        sizes->ptMinTrackSize.y = 570;
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        HWND control_window = (HWND)lp;
        if (control_window == title || control_window == subtitle) {
            SetTextColor(dc, RGB(255, 255, 255));
            SetBkColor(dc, RGB(20, 48, 78));
            return (LRESULT)banner;
        }
        SetTextColor(dc, RGB(27, 53, 79));
        SetBkColor(dc, RGB(242, 246, 250));
        return (LRESULT)page;
    }
    case WM_ERASEBKGND: {
        RECT rect;
        GetClientRect(window, &rect);
        FillRect((HDC)wp, &rect, page);
        rect.bottom = 79;
        FillRect((HDC)wp, &rect, banner);
        return 1;
    }
    case WM_NOTIFY: {
        NMLISTVIEW *notice = (NMLISTVIEW *)lp;
        if (notice->hdr.code == LVN_ITEMCHANGED && notice->iItem >= 0 &&
            (notice->uChanged & LVIF_STATE) && (notice->uNewState & LVIS_SELECTED) &&
            !(notice->uOldState & LVIS_SELECTED)) {
            if (notice->hdr.idFrom == RANK_LIST) {
                show_student((int)notice->lParam);
                update_layout();
            } else if (notice->hdr.idFrom == COURSE_LIST && !statistics_view && selected_student >= 0)
                choose_course(notice->iItem);
        }
        return 0;
    }
    case WM_COMMAND:
        if (HIWORD(wp) != BN_CLICKED) break;
        switch (LOWORD(wp)) {
        case FIND: find_or_add(0); break;
        case ADD_STUDENT: find_or_add(1); break;
        case DELETE_STUDENT:
            if (selected_student >= 0 && !statistics_view &&
                MessageBoxW(app, L"确定删除当前学生及其成绩？", L"删除学生",
                            MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) == IDOK) {
                if (remove_student_at(selected_student)) {
                    fill_ranking();
                    show_student(-1);
                    status(L"已删除学生记录。");
                } else save_error();
            }
            break;
        case STATS:
            statistics_view = !statistics_view;
            fill_details();
            SetWindowTextW(stats_button, statistics_view ? L"返回明细" : L"课程统计");
            status(statistics_view ? L"课程均分只统计已录入的成绩。" :
                   L"点选科目即可录入或修改分数。");
            break;
        case AGENT: run_agent(); break;
        case SAVE_SCORE: save_score(); break;
        case ADD_COURSE: add_course(); break;
        }
        update_layout();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, wchar_t *command, int show) {
    INITCOMMONCONTROLSEX common = {sizeof(common), ICC_LISTVIEW_CLASSES};
    WNDCLASSW wc = {0};
    MSG msg;
    char path[1024];
    int argc, result;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    (void)previous;
    (void)command;
    if (!argv) return 1;
    if (argc == 1) {
        if (GetFileAttributesW(L"guangzhou_demo.csv") == INVALID_FILE_ATTRIBUTES)
            CopyFileW(L"guangzhou_sample.csv", L"guangzhou_demo.csv", TRUE);
        strcpy(path, WORK_FILE);
    } else if (!as_utf8(argv[1], path, 1024)) path[0] = '\0';
    LocalFree(argv);
    if (!load_data(path)) {
        MessageBoxW(NULL, L"无法打开成绩 CSV。请检查文件路径、写入权限和表头。", L"成绩管理", MB_ICONERROR);
        return 1;
    }
    InitCommonControlsEx(&common);
    normal_font = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
    label_font = CreateFontW(-17, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
    title_font = CreateFontW(-25, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
    page = CreateSolidBrush(RGB(242, 246, 250));
    banner = CreateSolidBrush(RGB(20, 48, 78));
    wc.hInstance = instance;
    wc.lpfnWndProc = window_proc;
    wc.lpszClassName = L"GradeLabGZU";
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    if (!RegisterClassW(&wc) ||
        !CreateWindowExW(0, wc.lpszClassName, L"广州大学 · 学生成绩管理",
                         WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                         1040, 720, NULL, NULL, instance, NULL)) return 1;
    update_layout();
    ShowWindow(app, show);
    UpdateWindow(app);
    while ((result = GetMessageW(&msg, NULL, 0, 0)) > 0) {
        if (!IsDialogMessageW(app, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    DeleteObject(normal_font);
    DeleteObject(label_font);
    DeleteObject(title_font);
    DeleteObject(page);
    DeleteObject(banner);
    return result < 0 ? 1 : (int)msg.wParam;
}
