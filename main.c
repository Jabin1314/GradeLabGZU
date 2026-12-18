#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gradelab.h"
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

static const char csv_prefix[] = "id,school,";
Student students[MAX_STUDENTS];
int count;
int course_count;
char courses[MAX_COURSES][COURSE_NAME_LEN];
char data_file[1024] = SAMPLE_FILE;
int save_conflict;
static uint64_t loaded_version;

void dataset_version(char out[17]) {
    snprintf(out, 17, "%08x%08x", (unsigned)(loaded_version >> 32), (unsigned)loaded_version);
}

static FILE *open_csv(const char *path, const char *mode) {
#ifdef _WIN32
    wchar_t wide[1024];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, 1024))
        return NULL;
    return _wfopen(wide, *mode == 'r' ? L"r" : L"w");
#else
    return fopen(path, mode);
#endif
}

static void trim_newline(char *s) {
    s[strcspn(s, "\r\n")] = '\0';
}

static int read_line(const char *prompt, char *buf, size_t size) {
    for (;;) {
        int ch;
        printf("%s", prompt);
        fflush(stdout);
        if (!fgets(buf, (int)size, stdin)) return 0;
        if (strchr(buf, '\n') || (ch = getchar()) == '\n' || ch == EOF) {
            trim_newline(buf);
            return 1;
        }
        while ((ch = getchar()) != '\n' && ch != EOF) {}
        printf("输入过长，请重试。\n");
    }
}

int parse_int(const char *line, int min, int max, int *value) {
    char *end;
    long v;
    errno = 0;
    v = strtol(line, &end, 10);
    if (end == line || errno || v < min || v > max) return 0;
    while (isspace((unsigned char)*end)) ++end;
    if (*end) return 0;
    *value = (int)v;
    return 1;
}

static int read_int(const char *prompt, int min, int max, int *value) {
    char line[64];
    while (read_line(prompt, line, sizeof(line))) {
        if (parse_int(line, min, max, value)) return 1;
        printf("输入无效，请输入 %d 到 %d 之间的整数。\n", min, max);
    }
    return 0;
}

int find_student(const char *id) {
    int i;
    for (i = 0; i < count; ++i)
        if (strcmp(students[i].id, id) == 0) return i;
    return -1;
}

static int fingerprint(FILE *fp, uint64_t *version) {
    unsigned char bytes[4096];
    size_t read, i;
    uint64_t hash = UINT64_C(14695981039346656037);
    if (fseek(fp, 0, SEEK_SET)) return 0;
    while ((read = fread(bytes, 1, sizeof(bytes), fp)) != 0)
        for (i = 0; i < read; ++i)
            hash = (hash ^ bytes[i]) * UINT64_C(1099511628211);
    if (ferror(fp)) return 0;
    *version = hash;
    return 1;
}

static int file_version(const char *path, uint64_t *version) {
    FILE *fp = open_csv(path, "r");
    if (!fp) return 0;
    int ok = fingerprint(fp, version);
    fclose(fp);
    return ok;
}

static int write_data(void) {
    char temporary[sizeof(data_file) + 4];
    FILE *fp;
    int i, course, failed;
    uint64_t next_version;
    snprintf(temporary, sizeof(temporary), "%s.tmp", data_file);
    fp = open_csv(temporary, "w");
    if (!fp) { perror("保存失败"); return 0; }
    fprintf(fp, "id,school");
    for (course = 0; course < course_count; ++course) fprintf(fp, ",%s", courses[course]);
    fputc('\n', fp);
    for (i = 0; i < count; ++i) {
        fprintf(fp, "%s,%s", students[i].id, SCHOOL);
        for (course = 0; course < course_count; ++course) {
            fputc(',', fp);
            if (students[i].scores[course] != SCORE_MISSING)
                fprintf(fp, "%d", students[i].scores[course]);
        }
        fputc('\n', fp);
    }
    failed = ferror(fp);
    if (fclose(fp) != 0) failed = 1;
    if (!failed && !file_version(temporary, &next_version)) failed = 1;
#ifdef _WIN32
    wchar_t wide_temp[1024], wide_file[1024];
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, temporary, -1, wide_temp, 1024) &&
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data_file, -1, wide_file, 1024)) {
        if (!failed && MoveFileExW(wide_temp, wide_file, MOVEFILE_REPLACE_EXISTING)) {
            loaded_version = next_version;
            return 1;
        }
        DeleteFileW(wide_temp);
    }
#else
    if (!failed && rename(temporary, data_file) == 0) {
        loaded_version = next_version;
        return 1;
    }
    remove(temporary);
#endif
    fprintf(stderr, "写入或替换 CSV 失败。\n");
    return 0;
}

int save_data(void) {
    uint64_t current;
    int result = 0;
    save_conflict = 0;
#ifdef _WIN32
    char lock_path[sizeof(data_file) + 6];
    wchar_t wide_lock[1024];
    int attempt;
    HANDLE lock = INVALID_HANDLE_VALUE;
    snprintf(lock_path, sizeof(lock_path), "%s.lock", data_file);
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, lock_path, -1, wide_lock, 1024))
        return 0;
    for (attempt = 0; attempt < 16; ++attempt) {
        lock = CreateFileW(wide_lock, GENERIC_WRITE | DELETE, 0, NULL, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
        if (lock != INVALID_HANDLE_VALUE) break;
        if (GetLastError() != ERROR_SHARING_VIOLATION && GetLastError() != ERROR_ACCESS_DENIED)
            break;
        Sleep(20);
    }
    if (lock == INVALID_HANDLE_VALUE) return 0;
#endif
    if (file_version(data_file, &current)) {
        if (current == loaded_version) result = write_data();
        else {
            save_conflict = 1;
            fprintf(stderr, "数据已被更新，请重新打开文件后重试。\n");
        }
    }
#ifdef _WIN32
    CloseHandle(lock);
#endif
    return result;
}

int valid_code(const char *code) {
    if (!*code) return 0;
    for (; *code; ++code)
        if (!isalnum((unsigned char)*code) && *code != '-' && *code != '_') return 0;
    return 1;
}

static int valid_course(const char *name) {
    const unsigned char *p = (const unsigned char *)name;
    int i;
    if (!*p || *p == ' ' || strlen(name) >= COURSE_NAME_LEN ||
        name[strlen(name) - 1] == ' ') return 0;
    for (; *p; ++p)
        if (*p < 32 || *p == ',' || *p == '"' || *p == '\\' || *p == 127) return 0;
#ifdef _WIN32
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name, -1, NULL, 0)) return 0;
#endif
    for (i = 0; i < course_count; ++i)
        if (strcmp(courses[i], name) == 0) return 0;
    return 1;
}

int append_course(const char *name) {
    int i;
    if (course_count >= MAX_COURSES || !valid_course(name)) return 0;
    strcpy(courses[course_count], name);
    for (i = 0; i < count; ++i) students[i].scores[course_count] = SCORE_MISSING;
    ++course_count;
    if (save_data()) return 1;
    --course_count;
    return -1;
}

static int parse_header(char *line) {
    char *name = line;
    if (strncmp(name, "\xef\xbb\xbf", 3) == 0) name += 3;
    if (strncmp(name, csv_prefix, sizeof(csv_prefix) - 1) != 0) return 0;
    name += sizeof(csv_prefix) - 1;
    course_count = 0;
    while (name) {
        char *next = strchr(name, ',');
        if (next) *next++ = '\0';
        if (course_count >= MAX_COURSES || !valid_course(name)) return 0;
        strcpy(courses[course_count++], name);
        name = next;
    }
    return course_count > 0;
}

static int parse_student(char *line, Student *student) {
    char *school = strchr(line, ',');
    char *score;
    int course;
    if (!school) return 0;
    *school++ = '\0';
    if (strlen(line) >= sizeof(student->id) || !valid_code(line) ||
        find_student(line) >= 0) return 0;
    score = strchr(school, ',');
    if (!score) return 0;
    *score++ = '\0';
    if (strcmp(school, SCHOOL)) return 0;
    for (course = 0; course < course_count; ++course) {
        char *next = strchr(score, ',');
        if ((course < course_count - 1) != (next != NULL)) return 0;
        if (next) *next++ = '\0';
        if (!*score) student->scores[course] = SCORE_MISSING;
        else if (!parse_int(score, 0, 100, &student->scores[course])) return 0;
        score = next;
    }
    strcpy(student->id, line);
    return 1;
}

int load_data(const char *path) {
    FILE *fp = open_csv(path, "r");
    char line[MAX_COURSES * COURSE_NAME_LEN + 64];
    Student s = {{0}, {0}};
    int row = 1;
    if (!fp) { perror("读取失败"); return 0; }
    if (strlen(path) >= sizeof(data_file) - 6 || !fgets(line, sizeof(line), fp) ||
        strlen(line) == sizeof(line) - 1) goto invalid;
    trim_newline(line);
    if (!parse_header(line)) goto invalid;
    count = 0;
    while (fgets(line, sizeof(line), fp)) {
        ++row;
        if (strlen(line) == sizeof(line) - 1 || count == MAX_STUDENTS) goto invalid;
        trim_newline(line);
        if (!parse_student(line, &s)) goto invalid;
        students[count++] = s;
    }
    if (ferror(fp) || !fingerprint(fp, &loaded_version)) goto invalid;
    fclose(fp);
    strncpy(data_file, path, sizeof(data_file) - 1);
    data_file[sizeof(data_file) - 1] = '\0';
    fprintf(stderr, "已载入 %d 条记录。\n", count);
    return 1;
invalid:
    fclose(fp);
    fprintf(stderr, "CSV 读取失败（第 %d 行）。请检查路径、表头、格式或容量。\n", row);
    return 0;
}

static const char *const grade_names[LEVEL_COUNT] = {"挂科", "良好", "优秀"};
static const char *const grade_marks[LEVEL_COUNT] = {"挂", "良", "优"};

int grade_level(int score) {
    if (score < 60) return FAILED;
    if (score < 80) return GOOD;
    return EXCELLENT;
}

int total_score(const Student *student) {
    int course, total = 0;
    for (course = 0; course < course_count; ++course)
        if (student->scores[course] != SCORE_MISSING) total += student->scores[course];
    return total;
}

static int course_width(int course) {
    const unsigned char *p = (const unsigned char *)courses[course];
    int width = 0;
    for (; *p; ++p) {
        if (*p < 128) ++width;
        else if ((*p & 0xc0) == 0xc0) width += 2;
    }
    return width;
}

static int ranking_course_width(int course) {
    int width = course_width(course);
    return width < 6 ? 6 : width;
}

static void print_ranking_line(int id_width) {
    int course, column;
    printf("----  ");
    for (column = 0; column < id_width; ++column) putchar('-');
    for (course = 0; course < course_count; ++course) {
        printf("  ");
        for (column = 0; column < ranking_course_width(course); ++column) putchar('-');
    }
    puts("  ----");
}

static void print_student_details(const Student *student) {
    int course;
    printf("\n成绩明细 · %s\n\n", student->id);
    puts("科目        分数  等级");
    puts("--------    ----  ----");
    for (course = 0; course < course_count; ++course) {
        int score = student->scores[course];
        int width = course_width(course);
        printf("%s%*s    ", courses[course], width < 8 ? 8 - width : 0, "");
        if (score == SCORE_MISSING) puts("   -  待录入");
        else printf("%4d  %s\n", score, grade_names[grade_level(score)]);
    }
    puts("----------------------");
    printf("总分        %4d / %d\n", total_score(student), course_count * 100);
}

static int read_scores(Student *student) {
    int course;
    char prompt[COURSE_NAME_LEN + 24];
    for (course = 0; course < course_count; ++course) {
        snprintf(prompt, sizeof(prompt), "%s (0-100)：", courses[course]);
        if (!read_int(prompt, 0, 100, &student->scores[course])) return 0;
    }
    return 1;
}

static void query_student(void) {
    char id[ID_LEN];
    int pos;
    if (!read_line("输入学号：", id, sizeof(id))) return;
    pos = find_student(id);
    if (pos < 0) printf("未找到该学生。\n");
    else print_student_details(&students[pos]);
}

static void add_student(void) {
    Student s = {{0}, {0}};
    if (count >= MAX_STUDENTS) { printf("容量已满。\n"); return; }
    if (!read_line("学号：", s.id, sizeof(s.id)) || !s.id[0]) return;
    if (find_student(s.id) >= 0) { printf("学号已存在。\n"); return; }
    if (!valid_code(s.id)) {
        printf("学号只接受字母、数字、连字符和下划线。\n");
        return;
    }
    if (!read_scores(&s)) return;
    students[count++] = s;
    if (save_data()) printf("添加并保存成功。\n");
    else count--;
}

static void edit_student(void) {
    char id[ID_LEN]; int pos;
    Student previous, updated;
    if (!read_line("输入要修改的学号：", id, sizeof(id))) return;
    pos = find_student(id);
    if (pos < 0) { printf("未找到该学生。\n"); return; }
    previous = updated = students[pos];
    if (!read_scores(&updated)) return;
    students[pos] = updated;
    if (save_data()) printf("修改并保存成功。\n");
    else students[pos] = previous;
}

static void delete_student(void) {
    char id[ID_LEN], confirm[8]; int pos;
    if (!read_line("输入要删除的学号：", id, sizeof(id))) return;
    pos = find_student(id);
    if (pos < 0) { printf("未找到该学生。\n"); return; }
    if (!read_line("确认删除？输入 y：", confirm, sizeof(confirm)) ||
        (strcmp(confirm, "y") && strcmp(confirm, "Y"))) { printf("已取消。\n"); return; }
    if (remove_student_at(pos)) printf("删除并保存成功。\n");
}

int remove_student_at(int pos) {
    int i;
    Student removed = students[pos];
    for (i = pos; i < count - 1; ++i) students[i] = students[i + 1];
    count--;
    if (save_data()) return 1;
    for (i = count; i > pos; --i) students[i] = students[i - 1];
    students[pos] = removed;
    count++;
    return 0;
}

int compare_total(const void *a, const void *b) {
    const Student *x = (const Student *)a, *y = (const Student *)b;
    int difference = total_score(y) - total_score(x);
    if (difference) return difference;
    return strcmp(x->id, y->id);
}

static void ranking(int limit) {
    Student copy[MAX_STUDENTS];
    int i, course, id_width = 6;
    if (!count) { puts("总分排名\n\n暂无数据。"); return; }
    memcpy(copy, students, (size_t)count * sizeof(Student));
    qsort(copy, (size_t)count, sizeof(Student), compare_total);
    if (count < limit) limit = count;
    for (i = 0; i < limit; ++i) {
        int length = (int)strlen(copy[i].id);
        if (length > id_width) id_width = length;
    }

    printf("%s · 总分前 %d 名 / 共 %d 人\n\n", SCHOOL, limit, count);
    puts("优 优秀（80–100）   良 良好（60–79）   挂 挂科（0–59）\n");
    printf("名次  学号%*s", id_width - 4, "");
    for (course = 0; course < course_count; ++course) {
        int width = ranking_course_width(course);
        printf("  %*s%s", width - course_width(course), "", courses[course]);
    }
    puts("  总分");
    print_ranking_line(id_width);
    for (i = 0; i < limit; ++i) {
        printf("%4d  %-*s", i + 1, id_width, copy[i].id);
        for (course = 0; course < course_count; ++course) {
            int score = copy[i].scores[course];
            int width = ranking_course_width(course);
            if (score == SCORE_MISSING) printf("  %*s", width, "-");
            else printf("  %*d %s", width - 3, score, grade_marks[grade_level(score)]);
        }
        printf("  %4d\n", total_score(&copy[i]));
    }
    print_ranking_line(id_width);
}

void collect_statistics(CourseStats *stats, long *sum_total, int *warning) {
    int i, course;
    *sum_total = 0;
    *warning = 0;
    memset(stats, 0, (size_t)course_count * sizeof(*stats));
    for (i = 0; i < count; ++i) {
        int has_failure = 0;
        for (course = 0; course < course_count; ++course) {
            int score = students[i].scores[course];
            if (score == SCORE_MISSING) {
                stats[course].missing++;
                continue;
            }
            int level = grade_level(score);
            stats[course].levels[level]++;
            stats[course].sum += score;
            *sum_total += score;
            if (level == FAILED) has_failure = 1;
        }
        *warning += has_failure;
    }
}

static void statistics(int json) {
    int course, warning;
    long sum_total;
    CourseStats stats[MAX_COURSES];
    collect_statistics(stats, &sum_total, &warning);
    double average_total = count ? (double)sum_total / count : 0.0;
    if (json) {
        printf("{\"records\":%d,\"average_total\":%.2f,\"warning_count\":%d,\"max_total\":%d,\"courses\":[",
               count, average_total, warning, course_count * 100);
    } else {
        if (!count) { puts("暂无数据。"); return; }
        printf("  学生人数 %d      平均总分 %.2f / %d      至少挂一科 %d 人\n\n",
               count, average_total, course_count * 100, warning);
        puts("  科目          均分    挂科    良好    优秀    待录入");
    }
    for (course = 0; course < course_count; ++course) {
        const int *counts = stats[course].levels;
        int graded = count - stats[course].missing;
        double average = graded ? (double)stats[course].sum / graded : 0.0;
        int width = course_width(course);
        if (json)
        {
            printf("%s{\"name\":\"%s\",\"average\":", course ? "," : "", courses[course]);
            if (graded) printf("%.2f", average);
            else printf("null");
            printf(",\"failed\":%d,\"good\":%d,\"excellent\":%d,\"missing\":%d}",
                   counts[FAILED], counts[GOOD], counts[EXCELLENT], stats[course].missing);
        } else {
            printf("  %s%*s    ", courses[course], width < 8 ? 8 - width : 0, "");
            if (graded) printf("%6.2f", average);
            else printf("     -");
            printf("    %4d    %4d    %4d    %4d\n",
                   counts[FAILED], counts[GOOD], counts[EXCELLENT], stats[course].missing);
        }
    }
    if (json) puts("]}");
}

static void agent_analysis(void) {
    statistics(0);
    if (count)
        puts("\n规则建议\n\n"
             "  复核挂科记录，并按科目安排辅导。\n"
             "  运行 ai_agent.py 调用本地 Ollama 生成报告。");
}

static void menu(void) {
    puts("\n\n------------------------------------------------"
         "\n" SCHOOL " · 学生成绩管理"
         "\n------------------------------------------------"
         "\n"
         "\n  1 浏览前30     2 查询成绩     3 添加记录"
         "\n  4 修改记录     5 删除记录     6 课程统计"
         "\n  7 总分前10     8 Agent分析    0 退出"
         "\n");
}

int main(int argc, char **argv) {
    static const char *const action_titles[] = {
        NULL, NULL, "查询成绩", "添加记录", "修改记录",
        "删除记录", "课程统计", NULL, "Agent 分析"
    };
    int choice;
    const char *path = argc > 1 ? argv[1] : SAMPLE_FILE;
#ifdef _WIN32
    char utf8_path[1024];
    SetConsoleOutputCP(CP_UTF8);
    if (argc > 1) {
        int wide_count;
        wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), &wide_count);
        if (!wide || wide_count < 2 ||
            !WideCharToMultiByte(CP_UTF8, 0, wide[1], -1,
                                 utf8_path, sizeof(utf8_path), NULL, NULL)) {
            if (wide) LocalFree(wide);
            return 1;
        }
        LocalFree(wide);
        path = utf8_path;
    }
#endif
    if (!load_data(path)) return 1;
    if (argc == 3 && strcmp(argv[2], "--facts") == 0) {
        statistics(1);
        return 0;
    }
    for (;;) {
        menu();
        if (!read_int("请选择：", 0, 8, &choice)) break;
        putchar('\n');
        if (action_titles[choice]) printf("%s\n\n", action_titles[choice]);
        switch (choice) {
            case 1: ranking(30); break; case 2: query_student(); break;
            case 3: add_student(); break; case 4: edit_student(); break;
            case 5: delete_student(); break; case 6: statistics(0); break;
            case 7: ranking(10); break; case 8: agent_analysis(); break;
            case 0: printf("再见。\n"); return 0;
        }
    }
    return 0;
}
