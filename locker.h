#define DEFAULT_PROTOCOL 0
#define DB_FILE "lockerDB"
#define BUF_SIZE 4096
#define MAX_LOCKERS  100         //  사물함 최대 개수 (실제 개수는 서버 실행 시 입력)
#define PW_LEN       32          // 비밀번호 최대 길이 
#define CONTENT_LEN  256         // 내용물 최대 길이 

// 프로토콜
#define MENU_VIEW      1
#define MENU_REGISTER  2
#define MENU_OPEN      3
#define MENU_EXIT      4
#define ACK  "ACK" 

struct locker {
    int id;
    int status; // oepn: 0, lock: 1, approved = 2
    char content[CONTENT_LEN];
    char password[PW_LEN];
};

struct header {
    int numOfLockers;
    int pwLen;
};

struct flock {
    short I_type;
    off_t I_start;
    short I_whence;
    off_t I_len;
}