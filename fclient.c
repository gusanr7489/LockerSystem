#include <stdio.h>       
#include <stdlib.h>       
#include <string.h>     
#include <strings.h>    
#include <unistd.h>     
#include <sys/socket.h>  
#include <netinet/in.h>  
#include <arpa/inet.h>   
#include <signal.h>
#include <termios.h>
#include "locker.h"

void viewLockers(int fd);
void registerLocker(int connfd);
void openLocker(int connfd);
void returnLocker(int connfd);
int enterLocker(int connfd, const char *prompt);
void input(const char *s, char *buf, int size);
void recvMsg(int connfd, char* buf);
void sendMsg(int connfd, char* buf);
int isBack(char *buf);

int timer = 30; //비밀번호 틀릴시 잠금 걸리는 시간
//비밀번호 틀릴시 타이머
void alarmHandler(){
   timer -= 5; //5초마다 남은 잠금시간 출력
   if (timer > 0) {
      printf("%d초 후 잠금 해제\n", timer);
      fflush(stdout);
      alarm(5);
   }
   else {
      printf("잠금이 해제되었습니다.\n");
      fflush(stdout);
   }
}

 // 사물함 클라이언트 프로그램 
 int main (int argc, char* argv[])
 {
   int clientFd, port, result, menu;
   struct sockaddr_in serverAddr;
   char buf[BUF_SIZE];

   if (argc != 3) {
      fprintf(stderr, "사용법 : %s <host> <port>\n", argv[0]);
      exit(0);
   }

   port = atoi(argv[2]);
   clientFd = socket(AF_INET, SOCK_STREAM, DEFAULT_PROTOCOL);


   bzero((char *) &serverAddr, sizeof(serverAddr));
   serverAddr.sin_family = AF_INET;
   
   serverAddr.sin_addr.s_addr = inet_addr(argv[1]);
   serverAddr.sin_port = htons((unsigned short)port);


   do { /* 연결 요청 */
      result = connect(clientFd, &serverAddr,  sizeof(serverAddr));
      if (result == -1) sleep(1);
   } while (result == -1);
   
   printf("사물함 관리 시스템에 연결되었습니다.\n");
   while (1) {
      printf("\n========== 사물함 관리 시스템 ==========\n");
      printf("  1. 사물함 보기\n");
      printf("  2. 사물함 등록\n");
      printf("  3. 사물함 열기\n");
      printf("  4. 사물함 반납\n");
      printf("  5. 종료\n");
      printf("========================================\n");
      // 남는 버퍼 처리를 위해 input으로 받음
      input("선택: ", buf, sizeof(buf));
      menu = atoi(buf);

      if (menu < 1 || menu > 5) {
            printf("잘못된 선택입니다.\n");
            continue;
      }

      // 메뉴 코드 전송
      snprintf(buf, sizeof(buf), "%d", menu);
      sendMsg(clientFd, buf);

      switch (menu) {
      case MENU_VIEW:     viewLockers(clientFd);    break;
      case MENU_REGISTER: registerLocker(clientFd); break;
      case MENU_OPEN:     openLocker(clientFd);     break;
      case MENU_RETURN:   returnLocker(clientFd);   break;
      case MENU_EXIT:
            close(clientFd);
            printf("사물함 시스템을 종료합니다.\n");
            exit(0);
      }
   }
}

// 1. 사물함 보기
void viewLockers(int fd) {
    char msg[BUF_SIZE];
    recvMsg(fd, msg);
    printf("%s", msg);
}

// 2. 사물함 등록
void registerLocker(int connfd) {
   char buf[BUF_SIZE], msg[BUF_SIZE];

   // 사물함 번호 보냄: ACK 받을 때까지 처리, N 입력 시 처음 메뉴로 돌아감
   input("등록할 사물함 번호를 입력하세요: ", buf, sizeof(buf));
   while(1) {
      sendMsg(connfd, buf);
      if (isBack(buf)) {
         printf("메뉴로 돌아갑니다.\n");
         return;
      }
      recvMsg(connfd, msg);
      if (strcmp(msg, ACK) == 0) break;
      printf("%s", msg);              
      printf("처음 메뉴로 돌아가고 싶으면 N을 누르세요.\n");
      input("사물함 번호를 다시 입력하세요: ", buf, sizeof(buf));
   }

   input("넣을 내용물: ", buf, sizeof(buf));
   sendMsg(connfd, buf);

   // 비밀번호 설정, ACK 줄 때까지 반복, or N이나 n 입력
   char pw1[BUF_SIZE], pw2[BUF_SIZE];
   while(1){
      while(1){
      input("설정할 비밀번호: ", buf, sizeof(buf));
      if (isBack(buf)){
         sendMsg(connfd, buf);      // 서버에도 취소를 알림
         printf("메뉴로 돌아갑니다.\n");
         return;
      }
      strcpy(pw1, buf);
      input("설정할 비밀번호 확인: ", buf, sizeof(buf));
      if (isBack(buf)){
         sendMsg(connfd, buf);      // 서버에도 취소를 알림
         printf("메뉴로 돌아갑니다.\n");
         return;
      }
      strcpy(pw2, buf);
      if (strcmp(pw1, pw2) == 0) break;
      printf("비밀번호가 일치하지 않습니다. 다시 입력하세요.\n");
   }
   sendMsg(connfd, pw1);

   recvMsg(connfd, msg);
   if (strcmp(msg, ACK) == 0) break;
   printf("%s", msg);
   }
   recvMsg(connfd, msg);
   
if (strcmp(msg, ACK) == 0) {
    printf("사물함 등록이 완료되었습니다.\n");
    return;
   }
   
}

// 3. 사물함 열기
void openLocker(int connfd) {
   char buf[BUF_SIZE], msg[BUF_SIZE];

   // 번호 · 비밀번호 확인 (틀리면 30초 잠금), N 입력 시 메뉴로
   if (enterLocker(connfd, "\n열고 싶은 사물함 번호를 입력하세요: ")) return;

   // 내용물
   recvMsg(connfd, msg);                   
   printf("사물함이 열렸습니다.\n  내용물: %s\n", msg);

   input("새 내용물 (그대로 두려면 Enter): ", buf, sizeof(buf));
   sendMsg(connfd, buf);
   // 변경 결과
   recvMsg(connfd, msg);       
   printf("%s", msg);
   
   // 비밀번호 변경 여부 
   input("비밀번호를 변경하시겠습니까?(Y/N) ", buf, sizeof(buf));
   sendMsg(connfd, buf);
   if (strcmp(buf, "Y") != 0 && strcmp(buf, "y") != 0) return;   // 변경 안 함

   // 새 비밀번호: ACK 받을 때까지 반복, N 입력 시 취소
   input("새 비밀번호: ", buf, sizeof(buf));
   while (1) {
      sendMsg(connfd, buf);
      if (isBack(buf)) {
         printf("비밀번호 변경을 취소했습니다.\n");
         return;
      }
      recvMsg(connfd, msg);
      if (strcmp(msg, ACK) == 0) break;
      // 비밀번호 형식 오류
      printf("%s", msg);
      printf("취소하려면 N을 누르세요.\n");
      input("새 비밀번호를 다시 입력하세요: ", buf, sizeof(buf));
   }
   printf("비밀번호가 변경되었습니다.\n");
}

// 4. 사물함 반납
void returnLocker(int connfd) {
   char buf[BUF_SIZE], msg[BUF_SIZE];

   // 번호 · 비밀번호 확인 (틀리면 30초 잠금), N 입력 시 메뉴로
   if (enterLocker(connfd, "\n반납할 사물함 번호를 입력하세요: ")) return;

   // 내용물
   recvMsg(connfd, msg);
   printf("사물함이 열렸습니다.\n  내용물: %s\n", msg);

   // 반납 여부
   input("내용물을 꺼내고 반납하시겠습니까?(Y/N) ", buf, sizeof(buf));
   sendMsg(connfd, buf);
   if (strcmp(buf, "Y") != 0 && strcmp(buf, "y") != 0) {
      printf("반납을 취소했습니다.\n");
      return;
   }
   // 반납 결과
   recvMsg(connfd, msg);
   printf("%s", msg);
}

// 사물함 열기 · 반납 공통: 번호 입력 → 비밀번호 입력 (틀리면 30초 잠금)
// 성공하면 1, N 입력으로 취소하면 0 리턴
int enterLocker(int connfd, const char *prompt) {
   char buf[BUF_SIZE], msg[BUF_SIZE];

   input(prompt, buf, sizeof(buf));
    while (1) {
      sendMsg(connfd, buf);
      if (isBack(buf)) {
         printf("메뉴로 돌아갑니다.\n");
         return 1;
      }
      recvMsg(connfd, msg);
      if (strcmp(msg, ACK) == 0) break;
      // 없는 번호, 빈 사물함
      printf("%s", msg);              
      printf("처음 메뉴로 돌아가고 싶으면 N을 누르세요.\n");
      input("사물함 번호를 다시 입력하세요: ", buf, sizeof(buf));
   }

   input("비밀번호: ", buf, sizeof(buf));
   int count = 0;
   while (1) {
      sendMsg(connfd, buf);
      if (isBack(buf)) {
         printf("메뉴로 돌아갑니다.\n");
         return 1;
      }
      recvMsg(connfd, msg);
      if (strcmp(msg, ACK) == 0) break;
      // 비밀번호 틀림
      printf("%s", msg);           
      count++;   
      
      if(count < 5) {
         printf("처음 메뉴로 돌아가고 싶으면 N을 누르세요.\n");
         input("\n비밀번호를 다시 입력하세요: ", buf, sizeof(buf)); 
         continue; 
      }
      else {
         printf("비밀번호가 일치하지 않아 30초간 입력이 잠금됩니다.\n");
         fflush(stdout);

         timer = 30; //잠금 시간 초기화
         signal(SIGALRM, alarmHandler);
         alarm(5);

         while(timer > 0){
            pause();
         }
         
         //30초간 입력된 버퍼 비우기
         tcflush(STDIN_FILENO, TCIFLUSH);

         printf("처음 메뉴로 돌아가고 싶으면 N을 누르세요.\n");
         input("비밀번호를 다시 입력하세요: ", buf, sizeof(buf)); 
      }
   }
   return 0;
}

// 키보드 한 줄 입력
void input(const char *s, char *buf, int size) {
   int len;
   printf("%s", s);
   fflush(stdout);
   if (fgets(buf, size, stdin) == NULL) {      
      printf("\n입력이 끝나 종료합니다.\n");
      exit(0);
   }

   // fgets는 '\n'도 포함함. '\0'으로 바꿈
   len = strlen(buf);
   if (len > 0 && buf[len - 1] == '\n'){
      buf[len - 1] = '\0';      
   }
}

// 메세지 읽는 함수: '\0'이 나올 때까지 한 글자씩 읽어 buf에 담음
// 서버와 연결이 끊기면 프로그램 종료
void recvMsg(int connfd, char* buf) {
   int i = 0;
   int count = 0;
   char c;

   // count = read가 읽은 바이트 수
   while ( (count = read(connfd, &c, 1)) > 0 ) {
      if (c == '\0') break;
      if (i < BUF_SIZE - 1) {
         buf[i++] = c;
      }
   }
   buf[i] = '\0';

   if (count <= 0) {
      printf("서버와의 연결이 끊어졌습니다.\n");
      exit(1);
   }
}

// 메세지 보내는 함수
void sendMsg(int connfd, char* buf) {
   write(connfd, buf, strlen(buf) + 1);
}

int isBack(char *buf) {
   // buf가 N이거나 n이면 1 리턴
   return strcmp(buf, "N") == 0 || strcmp(buf, "n") == 0;
}
