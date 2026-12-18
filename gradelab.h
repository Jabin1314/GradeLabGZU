#ifndef GRADELAB_H
#define GRADELAB_H

#define MAX_STUDENTS 1000
#define ID_LEN 24
#define COURSE_NAME_LEN 64
#define MAX_COURSES 32
#define SCHOOL "广州大学"
#define SAMPLE_FILE "guangzhou_sample.csv"
#define WORK_FILE "guangzhou_demo.csv"
#define SCORE_MISSING (-1)

enum { FAILED, GOOD, EXCELLENT, LEVEL_COUNT };

typedef struct {
    char id[ID_LEN];
    int scores[MAX_COURSES];
} Student;

typedef struct {
    long sum;
    int levels[LEVEL_COUNT];
    int missing;
} CourseStats;

extern Student students[MAX_STUDENTS];
extern int count;
extern int course_count;
extern char courses[MAX_COURSES][COURSE_NAME_LEN];
extern char data_file[1024];
extern int save_conflict;

int load_data(const char *path);
int save_data(void);
void dataset_version(char out[17]);
int find_student(const char *id);
int valid_code(const char *code);
int parse_int(const char *line, int min, int max, int *value);
int grade_level(int score);
int total_score(const Student *student);
int compare_total(const void *a, const void *b);
int append_course(const char *name);
int remove_student_at(int index);
void collect_statistics(CourseStats *stats, long *sum_total, int *warning);

#endif
