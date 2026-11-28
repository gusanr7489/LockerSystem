#include <stdio.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <locker.h>
#define DEFAULT_PROTOCOL 0
#define MAXLINE 100

 /* 사물함 클라이언트 프로그램 */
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
      printf("  4. 종료\n");
      printf("========================================\n");
      // 남는 버퍼 처리를 위해 input으로 받음
      input("선택: ", buf, sizeof(buf));
      menu = atoi(buf);

      if (menu < 1 || menu > 4) {
            printf("잘못된 선택입니다.\n");
            continue;
      }

      // 메뉴 코드 전송
      sprintf(buf, "%d", menu);
      sendMsg(clientFd, buf);

      switch (menu) {
      case MENU_VIEW:     viewLockers(clientFd);    break;
      case MENU_REGISTER: registerLocker(clientFd); break;
      case MENU_OPEN:     openLocker(clientFd);     break;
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
      printf("%s", msg);              /* 없는 번호, 사용 중 */
      printf("처음 메뉴로 돌아가고 싶으면 N을 누르세요.\n");
      input("사물함 번호를 다시 입력하세요: ", buf, sizeof(buf));
   }
}

void recvMsg(int connfd, char* buf) {
   int flag = readLine(connfd, buf, BUF_SIZE);
   if(flag <= 0) {
      printf("서버와의 연결이 끊어졌습니다.\n");
      exit(1);
   }
}

void sendMsg(int connfd, char* buf) {
   write(connfd, buf, strlen(buf) + 1);
}

// 클라이언트로부터 메세지를 읽는 함수, buf에 메세지를 담음
int readLine(int connfd, char *buf, int size)
{
   int i = 0;
   int count = 0;
   char c;

   // flag = 파일이 읽은 바이트 수
   while (count = read(connfd, &c, 1) > 0 ) {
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

int isBack(char *buf) {
   // buf가 N이거나 n이면 1 리턴
   return strcmp(buf, "N") == 0 || strcmp(buf, "n") == 0;
}
