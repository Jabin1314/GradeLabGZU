#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "gradelab.h"

static int error(int code, const char *message) {
    printf("{\"error\":\"%s\"}\n", message);
    return code;
}

static void version_field(void) {
    char version[17];
    dataset_version(version);
    printf("\"version\":\"%s\"", version);
}

static void overview(void) {
    static Student sorted[MAX_STUDENTS];
    CourseStats stats[MAX_COURSES];
    long total;
    int warning, i;
    collect_statistics(stats, &total, &warning);
    memcpy(sorted, students, (size_t)count * sizeof(Student));
    qsort(sorted, (size_t)count, sizeof(Student), compare_total);
    printf("{");
    version_field();
    printf(",\"count\":%d,\"average\":%.2f,\"warning\":%d,\"max\":%d,\"ranking\":[",
           count, count ? (double)total / count : 0.0, warning, course_count * 100);
    for (i = 0; i < count && i < 30; ++i)
        printf("%s{\"id\":\"%s\",\"total\":%d}", i ? "," : "",
               sorted[i].id, total_score(&sorted[i]));
    printf("],\"courses\":[");
    for (i = 0; i < course_count; ++i) {
        int graded = count - stats[i].missing;
        printf("%s{\"name\":\"%s\",\"average\":", i ? "," : "", courses[i]);
        if (graded) printf("%.2f", (double)stats[i].sum / graded);
        else printf("null");
        printf(",\"failed\":%d,\"good\":%d,\"excellent\":%d,\"missing\":%d}",
               stats[i].levels[FAILED], stats[i].levels[GOOD], stats[i].levels[EXCELLENT],
               stats[i].missing);
    }
    puts("]}");
}

static void student_detail(const Student *student) {
    int i;
    printf("{");
    version_field();
    printf(",\"id\":\"%s\",\"total\":%d,\"max\":%d,\"courses\":[",
           student->id, total_score(student), course_count * 100);
    for (i = 0; i < course_count; ++i) {
        printf("%s{\"name\":\"%s\",\"score\":", i ? "," : "", courses[i]);
        if (student->scores[i] == SCORE_MISSING) printf("null");
        else printf("%d", student->scores[i]);
        printf("}");
    }
    puts("]}");
}

static int write_result(int success) {
    if (!success) return save_conflict ? error(5, "数据已更新，请刷新后重试。") :
                         error(6, "保存失败，请检查电脑上文件的读写权限。");
    printf("{");
    version_field();
    puts("}");
    return 0;
}

int wmain(int argc, wchar_t **argv) {
    char args[6][1024];
    char version[17];
    const char *action;
    int i, position, course, score, result;
    if (argc < 3 || argc > 7) return error(2, "请求参数错误。");
    for (i = 1; i < argc; ++i)
        if (!WideCharToMultiByte(CP_UTF8, 0, argv[i], -1, args[i - 1], 1024, NULL, NULL))
            return error(2, "请求参数过长。");
    if (!load_data(args[0])) return error(6, "无法读取电脑上的成绩文件。");
    action = args[1];
    if (!strcmp(action, "overview") && argc == 3) { overview(); return 0; }
    if (!strcmp(action, "detail") && argc == 4) {
        position = find_student(args[2]);
        if (position < 0) return error(3, "未找到该学号。");
        student_detail(&students[position]);
        return 0;
    }
    if (argc < 5) return error(2, "请求参数错误。");
    dataset_version(version);
    if (strcmp(args[2], version)) return error(5, "数据已更新，请刷新后重试。");
    if (!strcmp(action, "course") && argc == 5) {
        result = append_course(args[3]);
        if (result == 0) return error(2, "科目名称无效、重复或已达到 32 门上限。");
        return write_result(result > 0);
    }
    position = find_student(args[3]);
    if (!strcmp(action, "student") && argc == 5) {
        if (strlen(args[3]) >= ID_LEN || !valid_code(args[3]))
            return error(2, "学号只接受英文字母、数字、连字符和下划线，最多 23 字符。");
        if (position >= 0) return error(2, "学号已存在。");
        if (count == MAX_STUDENTS) return error(2, "学生人数已达上限。");
        strcpy(students[count].id, args[3]);
        for (i = 0; i < course_count; ++i) students[count].scores[i] = SCORE_MISSING;
        ++count;
        return write_result(save_data());
    }
    if (position < 0) return error(3, "未找到该学号。");
    if (!strcmp(action, "delete") && argc == 5) return write_result(remove_student_at(position));
    if (!strcmp(action, "score") && argc == 7) {
        if (!parse_int(args[4], 0, course_count - 1, &course))
            return error(2, "科目不存在。");
        score = SCORE_MISSING;
        if (*args[5] && !parse_int(args[5], 0, 100, &score))
            return error(2, "请输入 0–100 的整数，或留空表示待录入。");
        students[position].scores[course] = score;
        return write_result(save_data());
    }
    return error(2, "请求参数错误。");
}
