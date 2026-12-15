#include <stdio.h>        
#include <stdlib.h>       
#include <string.h>       
#include <strings.h>      
#include <unistd.h>       
#include <fcntl.h>        
#include <signal.h>       
#include <sys/socket.h>   
#include <netinet/in.h>   
#include <arpa/inet.h>    
#include <netdb.h>        
#include "locker.h"

void initLockerFile();
void session(int connfd);
void showLockers(int connfd, int fd);
void registerLocker(int connfd, int fd);
void openLocker(int connfd, int fd);
void returnLocker(int connfd, int fd);
int enterLocker(int connfd, int fd, struct locker *record);
int recvMsg(int connfd, char *buf, int size);
void readRecord(int fd, int idx, struct locker *record);
void writeRecord(int fd, int idx, struct locker *record);
void sendMsg(int connfd, const char *msg);
int isBack(char *buf);
int setPassword(int connfd, struct locker *record);
void lockRecord(int fd, int idx);
void unlockRecord(int fd, int idx);

// 사물함 파일 이름
char* dbFile = DB_FILE;
// 파일 헤더(사물함 개수, 패스워드 길이)
struct header header;
struct flock lock;

 // 파일 서버 프로그램 
 int main (int argc, char* argv[])
 {
   int listenfd, connfd, port, clientlen;
   FILE *fp;
   struct sockaddr_in serveraddr, clientaddr;
   struct hostent *hp;
   char *haddrp;

   // fork()로 생성되는 자식 프로세스 종료를 자동으로 처리함
   signal(SIGCHLD, SIG_IGN);

   if (argc < 2 || argc > 3) {
      fprintf(stderr, "사용법: %s <port> <> or <file name>\n", argv[0]);
      exit(0);
   }
   port = atoi(argv[1]);

   if(argc == 3) {
      dbFile = argv[2];
   }

   initLockerFile();

   listenfd = socket(AF_INET, SOCK_STREAM, DEFAULT_PROTOCOL);

   bzero((char *) &serveraddr, sizeof(serveraddr));
   serveraddr.sin_family = AF_INET;
   serveraddr.sin_addr.s_addr = htonl(INADDR_ANY);
   serveraddr.sin_port = htons((unsigned short)port);

   bind(listenfd, &serveraddr, sizeof(serveraddr));
   listen(listenfd, 5);

   while (1) {
      clientlen = sizeof(clientaddr);
      connfd = accept(listenfd, &clientaddr, &clientlen); 

      /* 클라이언트의 도메인 이름과 IP 주소 결정 */
     hp = gethostbyaddr((char *)&clientaddr.sin_addr.s_addr,
                                 sizeof(clientaddr.sin_addr.s_addr), AF_INET);
     
     haddrp = inet_ntoa(clientaddr.sin_addr);
     printf("서버: %s (%s) %d에 연결됨\n",
             hp->h_name, haddrp, clientaddr.sin_port);

      fflush(stdout);
      if (fork ( ) == 0) {
         close(listenfd); // 자식은 서버 대기 소켓이 필요 없음
         // 클라이언트 처리
         session(connfd);
         // 자식프로세스, 클라이언트 처리 후 종료
         close(connfd);
         exit (0);
      } else close(connfd); // 다음 연결 대기
   }  // while
 }  // main

// 기존 파일이면 파일 맨 앞에 저장된 헤더를 읽고 사물함 개수를 파악함
// 새 파일이면 사물함 개수를 입력 받아 빈 사물함을 파일로 저장
void initLockerFile(void) {
    int fd;
    struct locker *lockers;

    if ((fd = open(dbFile, O_RDWR | O_CREAT, 0600)) == -1) {
      perror(dbFile);
      exit(1);
   }

    // 헤더를 읽을 수 있으면 기존 파일 
    if (read(fd, (char *) &header, sizeof(header)) == sizeof(header)) {
      if (header.numOfLockers < 1 || header.numOfLockers > MAX_LOCKERS) {
         fprintf(stderr, "%s: 사물함 파일 형식이 올바르지 않습니다.\n", dbFile);
         exit(1);
      }
      if (header.pwLen < 1 || header.pwLen > PW_LEN - 1) {
         fprintf(stderr, "%s: 비밀번호 길이 설정이 올바르지 않습니다.\n", dbFile);
         exit(1);
      }

      printf("기존 사물함 파일 %s 사용 (사물함 %d개)\n", dbFile, header.numOfLockers);
      close(fd);
      return;
    }

    // 새 파일 : 사물함 개수 입력
    while (1) {
        printf("사물함 개수 입력 (1 ~ %d): ", MAX_LOCKERS);
        scanf("%d", &header.numOfLockers);
        if (header.numOfLockers >= 1 && header.numOfLockers <= MAX_LOCKERS) break;
        printf("1~%d 사이로 입력하세요.\n", MAX_LOCKERS);
    }

   // 새 파일 : 비밀번호 최대 길이 입력
    while (1) {
      printf("비밀번호 최대 길이 입력 (1 ~ %d): ", PW_LEN - 1);
      scanf("%d", &header.pwLen);
      if (header.pwLen >= 1 && header.pwLen < PW_LEN ) break;
      printf("1~%d 사이로 입력하세요.\n", PW_LEN - 1);
    }

   // 입력받은 개수만큼 동적 할당 
   lockers = (struct locker *) calloc(header.numOfLockers, sizeof(struct locker));
   for (int i = 0; i < header.numOfLockers; i++)
      lockers[i].id = i;

   // 초기화 사물함 파일에 기록
   lseek(fd, 0, SEEK_SET);
   write(fd, (char *) &header, sizeof(header));
   write(fd, (char *) lockers, header.numOfLockers * sizeof(struct locker));
   
   free(lockers);
   close(fd);
   printf("서버: 사물함 파일 %s 생성 (사물함 %d개)\n", dbFile, header.numOfLockers);
};

// server 자식 프로세스 <-> client 통신
void session(int connfd) {
   int fd;
   char buf[BUF_SIZE];
   
   // 생성된 파일 열기
   if((fd = open(dbFile, O_RDWR)) == -1) {
      perror(dbFile);
      return;
   }

   // 클라이언트가 메뉴 코드를 보내면 그에 맞게 처리
   while (recvMsg(connfd, buf, sizeof(buf))) {
      switch (atoi(buf)) {
      case MENU_VIEW:     showLockers(connfd, fd);    break;
      case MENU_REGISTER: registerLocker(connfd, fd); break;
      case MENU_OPEN:     openLocker(connfd, fd);     break;
      case MENU_RETURN:   returnLocker(connfd, fd);   break;
      case MENU_EXIT:     close(fd);                  return;
      default:            break;  
      }
   }
   close(fd);
   return;
};

// MENU_VIEW: 1 , 사물함 현황 보여줌
void showLockers(int connfd, int fd) {
   struct locker record;

   char list[BUF_SIZE], line[100];
   
   // 읽기 잠금
   lock.l_type = F_RDLCK;
   lock.l_start = 0;
   lock.l_whence = SEEK_SET;
   lock.l_len = 0;

   fcntl(fd, F_SETLKW, &lock);

   // 클라이언트에 보낼 메세지를 list에 모아서 한번에 전송
   strcpy(list, "\n---------- 사물함 현황 ----------\n");
   for (int i = 0; i < header.numOfLockers; i++) {
   // 파일에서 사물함 idx별로 읽음
   readRecord(fd, i, &record);
   if(record.status == 0) {
      sprintf(line, "[%d번] 비어 있음\n", record.id); 
   } else {
      sprintf(line, "[%d번] 사용 중\n", record.id); 
   }
   strcat(list, line);
   }
   strcat(list, "---------------------------------\n");

   lock.l_type = F_UNLCK; //잠금해제
   fcntl(fd, F_SETLKW, &lock);

   // 클라이언트에 전송
   sendMsg(connfd, list);
}

// MENU_REGISTER: 2 , 사물함 등록
void registerLocker(int connfd, int fd) {
   int idx;
   struct locker record, current;
   char buf[BUF_SIZE], pw[BUF_SIZE], content[BUF_SIZE];

   while(1) {
      // buf로 사물함 번호 읽음
      if (recvMsg(connfd, buf, sizeof(buf)) <= 0) return;
      if (isBack(buf)) return;
      idx = atoi(buf);

      // 사물함 번호 확인
      if(idx < 0 || idx >= header.numOfLockers) {
         char msg[100];
         snprintf(msg, sizeof(msg), "없는 사물함 번호입니다. (0 ~ %d)\n", header.numOfLockers - 1);
         sendMsg(connfd, msg);
         continue;
      }
      
      // 파일에서 사물함 읽음
      readRecord(fd, idx, &record);
      if(record.status > 0) {
         sendMsg(connfd, "이미 사용 중인 사물함입니다.\n");
         continue;
      }
      break;
   }
   
   // 사물함 등록 가능함을 알림
   sendMsg(connfd, ACK);

   // 사물함 등록을 위해 내용물 입력 받음
   if (recvMsg(connfd, content, sizeof(content)) <= 0) return;

   // 비밀번호 설정 (성공 시 record.password에 저장되고 ACK 전송됨)
   if (setPassword(connfd, &record) < 0) return;

   //쓰기 잠금
   lockRecord(fd, idx);
   
   // 재확인
   readRecord(fd, idx, &current);
   if(current.status == 1) {
      unlockRecord(fd, idx);
      sendMsg(connfd, "다른 사용자가 먼저 등록했습니다. \n다시 등록해주세요.");
      return;
   }
   // 파일에 사물함 내용 저장
   record.status = 1;
   strncpy(record.content, content, CONTENT_LEN - 1);
   record.content[CONTENT_LEN - 1] = '\0';
   writeRecord(fd, idx, &record);

   unlockRecord(fd, idx); //잠금해제

   sendMsg(connfd, ACK);
}

// MENU_OPEN: 3 , 사물함 열기, 내용물 수정
void openLocker(int connfd, int fd) {
   int idx;
   struct locker record;
   char buf[BUF_SIZE], content[BUF_SIZE];

   // 번호 · 비밀번호 확인 후 내용물 보냄 (취소 · 연결 끊김이면 -1)
   if ((idx = enterLocker(connfd, fd, &record)) < 0) return;

   //쓰기 잠금
   lockRecord(fd, idx);

   // 새 내용물로 저장
   if (recvMsg(connfd, content, sizeof(content)) <= 0 ) {
      unlockRecord(fd, idx); //잠금해제
      return;
   }

   if (strlen(content) == 0) {
      // 빈 입력(Enter)이면 기존 내용물 유지
      sendMsg(connfd, "내용물을 그대로 유지합니다.\n");
   } else {
      strncpy(record.content, content, CONTENT_LEN - 1);
      record.content[CONTENT_LEN - 1] = '\0';

      writeRecord(fd, idx, &record);

      sendMsg(connfd, "내용물이 변경되었습니다.\n");
   }

   // 비밀번호 변경 여부 확인 (Y/y일 때만 변경, 그 외는 아무것도 보내지 않음)
   if (recvMsg(connfd, buf, sizeof(buf)) <= 0) {
      unlockRecord(fd, idx); //잠금해제
      return;
   }

   if (strcmp(buf, "Y") != 0 && strcmp(buf, "y") != 0) {
      unlockRecord(fd, idx); //잠금해제
      return; 
   }

   // 새 비밀번호 설정 (N 입력 또는 연결 끊기면 -1 리턴)
   if (setPassword(connfd, &record) < 0) {
      unlockRecord(fd, idx); //잠금해제
      return;
   }

   writeRecord(fd, idx, &record);

   unlockRecord(fd, idx); //잠금해제
}

// 사물함 열기 · 반납 공통: 번호 확인 → 비밀번호 확인 → 내용물 보냄
// 성공하면 사물함 번호, N 입력 · 연결 끊김이면 -1 리턴
int enterLocker(int connfd, int fd, struct locker *record) {
   int idx;
   char buf[BUF_SIZE], pw[BUF_SIZE];

   // 사용 중인 사물함 열기
   while(1) {
      // buf로 사물함 번호 읽음
      if (recvMsg(connfd, buf, sizeof(buf)) <= 0) return -1;
      if (isBack(buf)) return -1;
      idx = atoi(buf);
      
      // 사물함 번호 확인
      if(idx < 0 || idx >= header.numOfLockers) {
         char msg[100];
         snprintf(msg, sizeof(msg), "없는 사물함 번호입니다. (0 ~ %d)\n", header.numOfLockers - 1);
         sendMsg(connfd, msg);
         continue;
      }
      // 파일에서 사물함 읽음
      readRecord(fd, idx, record);
      if(record->status == 0) {
         sendMsg(connfd, "비어 있는 사물함입니다.\n");
         continue;
      }
      break;
   }
   sendMsg(connfd, ACK);

   // 비밀번호 받기
   while(1) {
      recvMsg(connfd, pw, sizeof(pw));
      if (isBack(pw)) return -1;
      if (strcmp(pw, record->password) == 0) break;      
      sendMsg(connfd, "비밀번호가 틀렸습니다.\n");
   }
   sendMsg(connfd, ACK);

   // 내용물 보냄
   sendMsg(connfd, record->content);

   return idx;
}

// MENU_RETURN: 4 , 사물함 반납 (비어 있는 상태로 되돌림)
void returnLocker(int connfd, int fd) {
   int idx;
   struct locker record;
   char buf[BUF_SIZE];

   // 번호 · 비밀번호 확인 후 내용물 보냄
   if ((idx = enterLocker(connfd, fd, &record)) < 0) return;

   // 반납 여부 확인 (Y/y일 때만 반납, 그 외는 아무것도 보내지 않음)
   if (recvMsg(connfd, buf, sizeof(buf)) <= 0) return;
   if (strcmp(buf, "Y") != 0 && strcmp(buf, "y") != 0) return;

   //쓰기 잠금
   lockRecord(fd, idx);

   // 사물함 비우기
   record.status = 0;
   record.content[0] = '\0';
   record.password[0] = '\0';

   writeRecord(fd, idx, &record);

   unlockRecord(fd, idx); //잠금해제

   sendMsg(connfd, "사물함이 반납되었습니다.\n");
}

// 클라이언트로부터 메세지를 읽는 함수, buf에 메세지를 담음
int recvMsg(int connfd, char *buf, int size) {
   int i = 0;
   int count = 0;
   char c;

   // flag = 파일이 읽은 바이트 수
   while ((count = read(connfd, &c, 1)) > 0 ) {
   if (c == '\0') break;
   // size = buf size or content size or password size
   if (i < size - 1) {
      buf[i++] = c;
   }
   }
   buf[i] = '\0';
   // 성공적으로 읽었다면 0보다 큼
   return count > 0;
}

// 비밀번호 설정 및 변경
// 성공: record->password에 복사, 클라이언트에 ACK 전송, 0 리턴
// 실패: N 입력 또는 연결 끊김, -1 리턴
int setPassword(int connfd, struct locker *record) {
   char pw[BUF_SIZE];

   while(1) {
      // 패스워드 입력 받음
      if (recvMsg(connfd, pw, sizeof(pw)) <= 0) return -1;
      if (isBack(pw)) return -1;
      // 패스워드 자릿수 확인 ('\0' 자리 포함 PW_LEN 미만)
      if(strlen(pw) == 0 || strlen(pw) > header.pwLen) {
         char msg[100];
         snprintf(msg, sizeof(msg), "\n비밀번호 설정 오류 (1 ~ %d자)\n", header.pwLen - 1);
         sendMsg(connfd, msg);
         continue;
      }
      break;
   }
   strcpy(record->password, pw);
   sendMsg(connfd, ACK);
   return 0;
}

// 파일에서 idx 사물함 열기
void readRecord(int fd, int idx, struct locker *record) {
   // idx번 사물함 위치로 이동해서 사물함 하나만큼 읽음
   lseek(fd, sizeof(struct header) + idx * sizeof(struct locker), SEEK_SET);
   read(fd, record, sizeof(struct locker));
}

void writeRecord(int fd, int idx, struct locker *record) {
   // idx번 사물함 위치로 이동해서 사물함 하나만큼 씀
   lseek(fd, sizeof(struct header) + idx * sizeof(struct locker), SEEK_SET);
   write(fd, record, sizeof(struct locker));
}

// 클라이언트에 메세지 전송
void sendMsg(int connfd, const char *msg) {
   write(connfd, msg, strlen(msg) + 1); // '\0'까지 포함
}

int isBack(char *buf) {
   // buf가 N이거나 n이면 1 리턴
   return strcmp(buf, "N") == 0 || strcmp(buf, "n") == 0;
}

// idx번 사물함 쓰기 잠금
void lockRecord(int fd, int idx) {
   lock.l_type = F_WRLCK;
   lock.l_start = sizeof(struct header) + idx * sizeof(struct locker);
   lock.l_whence = SEEK_SET;
   lock.l_len = sizeof(struct locker);
   fcntl(fd, F_SETLKW, &lock);
}

// idx번 사물함 잠금 해제
void unlockRecord(int fd, int idx) {
   lock.l_type = F_UNLCK;
   lock.l_start = sizeof(struct header) + idx * sizeof(struct locker);
   lock.l_whence = SEEK_SET;
   lock.l_len = sizeof(struct locker);
   fcntl(fd, F_SETLKW, &lock);
}
