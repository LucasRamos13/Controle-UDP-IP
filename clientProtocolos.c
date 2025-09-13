#include <stdio.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <pthread.h>
#include <signal.h>
#include <math.h>
#include <X11/Xlib.h>
#include <time.h>
#include <unistd.h>
#include <netinet/in.h>
#include "graph.c"

int sock;
struct sockaddr_in echoserver;
#define BUFFSIZE 255
char buffer[BUFFSIZE];

void Die(char *mess) { perror(mess); zerarBuffer(); exit(1); }


#define MSREENVIAR 10
#define MSLIGAR 500
#define MSREENVIARMSG 350

typedef struct No {
    int seq;
    int valor;
    int comando; //1 para abrir, 2 para fechar (não necessário, apenas para compatibilidade)
    char* msg;
    struct No* proximo;
    struct timespec execucao;
} No;
struct No* cabeca;

int anguloAtual      = 50;
int margemErroAbrir  = 0;
int margemErroFechar = 0;
int nivelAtual       = 50;
struct timespec Tnivel;
int seqAtual         = 1;
bool ligado          = false;
int size;

pthread_mutex_t mutexGrap  = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutexAngulos  = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutexBuff  = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutexNivel  = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutexSeq  = PTHREAD_MUTEX_INITIALIZER;

//Para controle: (ganhos na função de controle)
const double KP       = 1.0;     
const double KI       = 0.0005;
const double KD	      = 0.0;
static double i       = 0.0;
#define MSCTRL 100
int nivelAnterior = 0;
double derivada = 0.0;

//Para grafico:
#define MSGRAPH 50
double x = 0;

//Buffer (lista encadeada) de comandos recebidos________________________________________________

void inserir(const char* comand) {
  //printf("AAAInserir\n");
  if (comand == NULL) return;
  char *comando = malloc(strlen(comand)+1);
  strcpy(comando, comand);
  pthread_mutex_lock(&mutexBuff);
    No* novo = malloc(sizeof(No));
    novo->msg = malloc(strlen(comando) + 1);
    strcpy(novo->msg, comando);
    clock_gettime(CLOCK_MONOTONIC_RAW, &novo->execucao);
    char *temp;
    temp = strtok(comando, "#");
    if(strcmp(temp, "OpenValve") == 0) {
      novo->comando = 1;
    }
    if(strcmp(temp, "CloseValve") == 0) {
      novo->comando = 2;
    }
    temp = strtok(NULL, "#");
    novo->seq = atoi(temp);
    temp = strtok(NULL, "!");
    
    novo->valor = atoi(temp);
    novo->proximo = NULL;

    if (cabeca == NULL) {
        cabeca = novo;
        pthread_mutex_unlock(&mutexBuff);
        //free(comando);
        return;
    }


    No* atual = cabeca;
    while (atual->proximo != NULL) {
        atual = atual->proximo;
    }
    atual->proximo = novo;
    //free(comando);
    pthread_mutex_unlock(&mutexBuff);
}

void zerarBuffer() {
  pthread_mutex_lock(&mutexBuff);
    No* atual;
    while (cabeca != NULL) {
        atual = cabeca;
        cabeca = cabeca->proximo;
        free(atual->msg);
        free(atual);
    }
  pthread_mutex_unlock(&mutexBuff);
}

void finalizar(int sig) {
    zerarBuffer(); 
    exit(0);
}

//_________________________________________________________________________________________________

void iniciar(){
  pthread_mutex_lock(&mutexAngulos);
  pthread_mutex_lock(&mutexBuff);
  pthread_mutex_lock(&mutexGrap);
  pthread_mutex_lock(&mutexNivel);
  pthread_mutex_lock(&mutexSeq);
  anguloAtual      = 50;
  margemErroAbrir  = 0;
  margemErroFechar = 0;
  nivelAtual       = 50;
  seqAtual         = 1;
  i                = 0.0;
  ligado           = true;
  x = 0;
  pthread_mutex_unlock(&mutexAngulos);
  pthread_mutex_unlock(&mutexSeq);
  pthread_mutex_unlock(&mutexBuff);
  pthread_mutex_unlock(&mutexGrap);
  pthread_mutex_unlock(&mutexNivel);
}

void removerIncerteza(int seq, int comando){
  //printf("AAARemover incerteza\n");
  //comando = 1 : abrir
  //comando = 2 : fechar
    No* atual = cabeca;
    No* anterior = NULL;
    
    pthread_mutex_lock(&mutexAngulos);
    while (atual != NULL && (atual->seq != seq)) {
        anterior = atual;
        atual = atual->proximo;
    }
    if (atual != NULL){
      if(comando == 1){
        margemErroAbrir -= atual->valor;
        anguloAtual     += atual->valor;
      }
      if(comando == 2){
        margemErroFechar -= atual->valor;
        anguloAtual      -= atual->valor;
      }
      
      if(margemErroAbrir<0) margemErroAbrir = 0;
      if(margemErroFechar<0) margemErroFechar = 0;
      pthread_mutex_unlock(&mutexAngulos);

      pthread_mutex_lock(&mutexBuff);
      if (anterior == NULL) {
          cabeca = atual->proximo;
      } else {
          anterior->proximo = atual->proximo;
      }
      pthread_mutex_unlock(&mutexBuff);
      free(atual->msg);
      free(atual);
    }else{
      pthread_mutex_unlock(&mutexAngulos);
    }
    printf("Recebido resposta do seq: %d, AnguloAtual: %d, incertezaAbrir:%d, incertezaFechar: %d\n", seq, anguloAtual, margemErroAbrir, margemErroFechar);
}

void *receberResposta(){
  struct sockaddr_in echoclient;
  unsigned int  clientlen;
  char bufferR[BUFFSIZE];
  char *aux3;
  int received;
  clientlen = sizeof(echoclient);

  while(1){
    //printf("AAAReceberResposta\n");
    received = recvfrom(sock, bufferR, BUFFSIZE, 0, (struct sockaddr *) &echoclient, &clientlen);
    if (received < 0) {
      Die("Failed to receive message");
    }else{
      //printf("recebido: %s\n", bufferR);
      bufferR[received] = '\0';        /* Assure null terminated string */
    }
    
    if(strcmp(bufferR, "Start#OK!") == 0){
      if(!ligado){
        iniciar();
      }
    } else if(strcmp(bufferR, "Comm#OK!") == 0){
    }else if(strcmp(bufferR, "Err!") == 0){
    }else if(strncmp(bufferR, "Max#", 4) == 0){
      aux3 = strtok(bufferR, "#");
    }else if(strncmp(bufferR, "Level#", 6) == 0){
      aux3 = strtok(bufferR, "#");
      aux3 = strtok(NULL, "#");
      pthread_mutex_lock(&mutexNivel);
      //printf("AAAtoi1\n");
      nivelAnterior = nivelAtual;
      nivelAtual = atoi(strtok(aux3, "!"));
      pthread_mutex_unlock(&mutexNivel);
      clock_gettime(CLOCK_MONOTONIC_RAW, &Tnivel);
    }else if(strncmp(bufferR, "Open#", 5) == 0){
      aux3 = strtok(bufferR, "#");
      aux3 = strtok(NULL, "#");
      //printf("AAAtoi2\n");
      removerIncerteza(atoi(strtok(aux3, "!")), 1);
    }else if(strncmp(bufferR, "Close#", 6) == 0){
      //printf("receber Resposta close\n");
      aux3 = strtok(bufferR, "#");
      aux3 = strtok(NULL, "#");
      //printf("AAAtoi3\n");
      removerIncerteza(atoi(strtok(aux3, "!")), 2);
    }
  }
}

void *reenviarComandos() {
  struct timespec agora3, proxima2;
  clock_gettime(CLOCK_MONOTONIC_RAW, &agora3);
  clock_gettime(CLOCK_MONOTONIC_RAW, &proxima2);
  while(1){
    //printf("AAAReenviarComandos\n");
    pthread_mutex_lock(&mutexBuff);
    for (No *atual = cabeca; atual != NULL; atual = atual->proximo) {
      long int dif = (agora3.tv_sec - atual->execucao.tv_sec)*1000 + (agora3.tv_nsec - atual->execucao.tv_nsec)/1000000;
        if (dif >= MSREENVIARMSG) {
          if (atual->msg != NULL){ sendto(sock, atual->msg, strlen(atual->msg), 0, (struct sockaddr *) &echoserver, sizeof(echoserver)); printf("reenviado msg %s\n",atual->msg);}
          clock_gettime(CLOCK_MONOTONIC_RAW, &agora3);
          atual->execucao = agora3;
        }
    }
    pthread_mutex_unlock(&mutexBuff);
    clock_gettime(CLOCK_MONOTONIC_RAW, &proxima2);
    proxima2.tv_nsec += MSREENVIAR * 1000000L;
    if (proxima2.tv_nsec >= 1000000000L) {
        proxima2.tv_nsec -= 1000000000L;
        proxima2.tv_sec += 1;
    }

     do {
        clock_gettime(CLOCK_MONOTONIC_RAW, &agora3);
    } while ((agora3.tv_sec < proxima2.tv_sec) ||
             (agora3.tv_sec == proxima2.tv_sec &&
              agora3.tv_nsec < proxima2.tv_nsec));
  }
}

//_________________________________________________________________________________________________

void *grafico(void *arg){
  
    struct timespec proxima1, agora2, antigo;
    clock_gettime(CLOCK_MONOTONIC_RAW, &proxima1);
    clock_gettime(CLOCK_MONOTONIC_RAW, &agora2);
    clock_gettime(CLOCK_MONOTONIC_RAW, &antigo);
    while(1){
      double test = (agora2.tv_sec-antigo.tv_sec)*1000 + (agora2.tv_nsec-antigo.tv_nsec)/1000000;
      //if(ligado) printf("Nivel - %d - %.2f ms - Angulo: %d - seq: %d - margem abrir/fechar: %d/%d\n", nivelAtual, test, anguloAtual, seqAtual, margemErroAbrir, margemErroFechar);
      if(ligado){
	x += test*0.001;
	pthread_mutex_lock(&mutexGrap);
	datadraw(arg, x, (double) nivelAtual, (double) anguloAtual, 80);
	pthread_mutex_unlock(&mutexGrap);
      }
        antigo = agora2;
	clock_gettime(CLOCK_MONOTONIC_RAW, &proxima1);
        proxima1.tv_nsec += MSGRAPH * 1000000L;
        if (proxima1.tv_nsec >= 1000000000L) {
            proxima1.tv_nsec -= 1000000000L;
            proxima1.tv_sec += 1;
        }
	
        do {
            clock_gettime(CLOCK_MONOTONIC_RAW, &agora2);
        } while ((agora2.tv_sec < proxima1.tv_sec) ||
                 (agora2.tv_sec == proxima1.tv_sec &&
                  agora2.tv_nsec < proxima1.tv_nsec));
    }
}

void ligarPlanta(){
  struct timespec prox, agora1;
  clock_gettime(CLOCK_MONOTONIC_RAW, &prox);
  while(!ligado){
    clock_gettime(CLOCK_MONOTONIC_RAW, &agora1);
    sendto(sock, "Start!", 7, 0, (struct sockaddr *) &echoserver, sizeof(echoserver));
    clock_gettime(CLOCK_MONOTONIC_RAW, &prox);
    prox.tv_nsec += MSLIGAR * 1000000L;
      if (prox.tv_nsec >= 1000000000L) {
          prox.tv_nsec -= 1000000000L;
              prox.tv_sec += 1;
      }
      do {
          clock_gettime(CLOCK_MONOTONIC_RAW, &agora1);
      } while ((agora1.tv_sec < prox.tv_sec) ||
                (agora1.tv_sec == prox.tv_sec &&
                agora1.tv_nsec < prox.tv_nsec));
    
  }
}
//_________________________________________________________________________________________________

int main(int argc, char *argv[]) {
  clock_gettime(CLOCK_MONOTONIC_RAW, &Tnivel);
  if (!XInitThreads()) {  
        fprintf(stderr, "Falha ao inicializar Xlib para uso com threads\n");
        return EXIT_FAILURE;
    }
//   signal(SIGINT, finalizar);
  Tdataholder *data = datainit(1280,480,500,110,45,0,0);
  if(argc!=3 && argc!=4){
    printf("Uso automatico: ./client <ip> <porta>\n");
    printf("Uso manual(envia o comando 1 vez): ./client <ip> <porta> <comando>\n");
    exit(0);
  }else{
    printf("Abrindo no IP: %s\nPorta: %s\n", argv[1], argv[2]);
  }
  /* Create the UDP socket */
  if ((sock = socket(PF_INET, SOCK_DGRAM, IPPROTO_UDP)) < 0) {
    Die("Failed to create socket");
  }
  /* Construct the server sockaddr_in structure */
  memset(&echoserver, 0, sizeof(echoserver));       /* Clear struct */
  echoserver.sin_family = AF_INET;                  /* Internet/IP */
  echoserver.sin_addr.s_addr = inet_addr(argv[1]);  /* IP address */
  echoserver.sin_port = htons(atoi(argv[2]));       /* server port */
  
  if(argc==4){
    sendto(sock, argv[3], strlen(argv[3])+1, 0, (struct sockaddr *) &echoserver, sizeof(echoserver));
    exit(0);
  }
  
  
  pthread_t threadReenviar, threadOuvir, threadGrafico;
  
  int iret4, iret5, iret6;
  
   iret4 = pthread_create( &threadReenviar, NULL, reenviarComandos, NULL);
	     if(iret4)
	     {
	         printf("Error - pthread_create() return code: %d\n",iret4);
	         exit(EXIT_FAILURE);
	     }
    iret5 = pthread_create( &threadOuvir, NULL, receberResposta, NULL);
	     if(iret5)
	     {
	         printf("Error - pthread_create() return code: %d\n",iret5);
	         exit(EXIT_FAILURE);
	     }
    iret6 = pthread_create( &threadGrafico, NULL, grafico, data);
	     if(iret6)
	     {
	         printf("Error - pthread_create() return code: %d\n",iret6);
	         exit(EXIT_FAILURE);
	     }
    
  struct timespec proxima, agora;
  clock_gettime(CLOCK_MONOTONIC_RAW, &proxima);
  SDL_Event e;
  while(1){
    //printf("AAAMain\n");
    clock_gettime(CLOCK_MONOTONIC_RAW, &agora);
    int dt_ms = (agora.tv_sec - Tnivel.tv_sec)*1000 + (agora.tv_nsec - Tnivel.tv_nsec)/1000000;
    if(!ligado){
      ligarPlanta();
    }else{
      pthread_mutex_lock(&mutexAngulos);
      sendto(sock, "GetLevel!", 10, 0, (struct sockaddr *) &echoserver, sizeof(echoserver));
      int erro = 80 - nivelAtual;
      double anguloAlvoAux = 50;
      if(nivelAtual != nivelAnterior && dt_ms>0){
	derivada = (nivelAtual - nivelAnterior)/dt_ms;
      }
	anguloAlvoAux = KP * erro + i + (KD*derivada);
	anguloAlvoAux *= 0.01;
      //printf("anguloAlvoAux: %.2f, erro: %d, i: %.2f, D: %.2f\n", anguloAlvoAux, erro, i, (derivada*KD));
	if(erro > 20){
	  anguloAlvoAux = 1.0;
	}else if(erro < -20){
	  anguloAlvoAux = -1.0;
	}
        else if (anguloAlvoAux > 1.0) {
            anguloAlvoAux = 1.0;
            if (erro < 0) i += KI * erro * dt_ms; 
        }
        else if (anguloAlvoAux < 0.0) {
            anguloAlvoAux = 0.0;
            if (erro > 0) i += KI * erro * dt_ms; 
        }
        else {
            i += KI * erro * dt_ms;
        }
      /*i += KI * erro * dt_ms;
      
      double anguloAlvo;
      double anguloAlvoAux = KP * erro + i;
      printf("angulo alvo: %.2f, aux e i: %.2f, %.2f\n", anguloAlvo, anguloAlvoAux, i);
      if (anguloAlvoAux > 1.0) anguloAlvoAux = 1.0;
      if (anguloAlvoAux < 0.0) anguloAlvoAux = 0.0;*/
      double anguloAlvo = ((200.0 / M_PI) * asin(anguloAlvoAux));
      //printf("anguloalvo: %.2f, asinAUX: %.2f\n", anguloAlvo, asin(anguloAlvoAux));
      //anguloAlvo -= (margemErroAbrir-margemErroFechar);
      int movimento = anguloAlvo-anguloAtual;
      if(movimento >  1) movimento =  1;
      if(movimento < -1) movimento = -1;
      if(movimento > 0){
        char *aux1 = malloc(100);
        if (anguloAlvo > 100.0 - margemErroAbrir) {
            anguloAlvo = 100.0 - margemErroAbrir;
	    movimento = anguloAlvo-anguloAtual;
	    //movimento = 0;
	    if(movimento > 1) movimento = 1;
	    if(movimento < -1) movimento = -1;
        }
	sprintf(aux1, "%s%d%s%d%s", "OpenValve#", seqAtual, "#", movimento, "!");
        size = strlen(aux1) + 1;
	if(movimento!=0){
	margemErroAbrir += movimento;
        sendto(sock, aux1, size, 0, (struct sockaddr *) &echoserver, sizeof(echoserver));
	printf("enviado: %s, AnguloAtual: %d, incertezaAbrir:%d, incertezaFechar: %d\n", aux1, anguloAtual, margemErroAbrir, margemErroFechar);
	inserir(aux1);
	//free(aux1);
	pthread_mutex_lock(&mutexSeq);
        seqAtual += 1;
	pthread_mutex_unlock(&mutexSeq);}
      }
      if(movimento < 0){
        char *aux2 = malloc(100);
        if (anguloAlvo < 0.0 + margemErroFechar) {
            anguloAlvo = 0.0 + margemErroFechar;
            movimento = 0;
	    //movimento = anguloAlvo-anguloAtual;
	    if(movimento > 1) movimento = 1;
	    if(movimento < -1) movimento = -1;
        }
        sprintf(aux2, "%s%d%s%d%s", "CloseValve#", seqAtual, "#", -1*movimento, "!");
        int size = strlen(aux2) + 1;
	if(movimento!=0){
	margemErroFechar -= movimento;
	printf("enviado: %s, AnguloAtual: %d, incertezaAbrir:%d, incertezaFechar: %d\n", aux2, anguloAtual, margemErroAbrir, margemErroFechar);
        sendto(sock, aux2, size, 0, (struct sockaddr *) &echoserver, sizeof(echoserver));
	inserir(aux2);
	//free(aux2);
	pthread_mutex_lock(&mutexSeq);
        seqAtual += 1;
	pthread_mutex_unlock(&mutexSeq);}
      }
    pthread_mutex_unlock(&mutexAngulos);
    }
      clock_gettime(CLOCK_MONOTONIC_RAW, &proxima);
      proxima.tv_nsec += MSCTRL * 1000000L;
      if (proxima.tv_nsec >= 1000000000L) {
          proxima.tv_nsec -= 1000000000L;
              proxima.tv_sec += 1;
      }

      do {
          clock_gettime(CLOCK_MONOTONIC_RAW, &agora);
	  if(SDL_PollEvent(&e) != 0){
	    if(e.type == SDL_QUIT){
	      finalizar(0);
	    }
	  }
      } while ((agora.tv_sec < proxima.tv_sec) ||
                (agora.tv_sec == proxima.tv_sec &&
                agora.tv_nsec < proxima.tv_nsec));
  }

  
}


