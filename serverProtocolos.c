#include <stdio.h>
#include <stdbool.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <pthread.h>
#include <X11/Xlib.h>
#include <math.h>
#include <time.h>
#include <netinet/in.h>
#include "graph.c"

//Para planta
typedef struct No {
    char* valor;
    struct No* proximo;
    struct timespec execucao;
} No;
struct No* cabeca;

double inAngle = 50.0;
double ouAngle = 0.0;
double level   = 0.4;
double MAX     = 100;
double delta   = 0.0;
bool   ligado  = false;
long int T     = 0;
double x = 0;

#define MSPLANT 10
#define MSCLEAN 1000

//pq é melhor prevenir que remediar
pthread_mutex_t mutexMax    = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutexBuffer = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutexDelta  = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutexAngle  = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutexGraph  = PTHREAD_MUTEX_INITIALIZER;

//Para gráfico
#define MSGRAPH 50

//Para comunicacao
#define BUFFSIZE 255
void Die(char *mess) { perror(mess); zerarBuffer(); exit(1); }
void *plant();
void *removerAntigos();
void *grafico();

//Graficar______________________________________________________________________________________
void *grafico(void *arg){
    struct timespec proxima, agora, antigo;
    clock_gettime(CLOCK_MONOTONIC_RAW, &proxima);
    clock_gettime(CLOCK_MONOTONIC_RAW, &agora);
    clock_gettime(CLOCK_MONOTONIC_RAW, &antigo);
    while(1){
      double tst = (agora.tv_sec-antigo.tv_sec)*1000 + (agora.tv_nsec-antigo.tv_nsec)/1000000;
      //printf("Nivel - %.2f - %d ms - angulos: %.6f, %.6f\n", level, tst, inAngle, ouAngle);
      pthread_mutex_lock(&mutexGraph);
      
      if(ligado && arg != NULL){
      double Glevel = level*100, Gin = inAngle, Gou = ouAngle;
      if(Gin>110){Gin = 110;}if(Gin<0){Gin = 0;}
	datadraw(arg, x, Glevel, Gin, Gou);
	//datadraw(Tdataholder *data, double time, double level, double inangle, double outangle); 
	x += tst*0.001;
      }
      antigo = agora;
      pthread_mutex_unlock(&mutexGraph);
      clock_gettime(CLOCK_MONOTONIC_RAW, &proxima);
        proxima.tv_nsec += MSGRAPH * 1000000L;
        if (proxima.tv_nsec >= 1000000000L) {
            proxima.tv_nsec -= 1000000000L;
            proxima.tv_sec += 1;
        }

        do {
            clock_gettime(CLOCK_MONOTONIC_RAW, &agora);
        } while ((agora.tv_sec < proxima.tv_sec) ||
                 (agora.tv_sec == proxima.tv_sec &&
                  agora.tv_nsec < proxima.tv_nsec));
    }
}

//Buffer (lista encadeada) de comandos recebidos________________________________________________

void inserir(const char* comando) {
    if (comando == NULL) return;
    pthread_mutex_lock(&mutexBuffer);
    No* novo = malloc(sizeof(No));
    novo->valor = malloc(strlen(comando) + 1);
    strcpy(novo->valor, comando);
    clock_gettime(CLOCK_MONOTONIC_RAW, &novo->execucao);
    novo->proximo = NULL;

    if (cabeca == NULL) {
        cabeca = novo;
        pthread_mutex_unlock(&mutexBuffer);
        return;
    }

    No* atual = cabeca;
    while (atual->proximo != NULL) {
        atual = atual->proximo;
    }
    atual->proximo = novo;
    pthread_mutex_unlock(&mutexBuffer);
}

No* contemDuplicata(const char *texto) {
    pthread_mutex_lock(&mutexBuffer);
    for (No *atual = cabeca; atual != NULL; atual = atual->proximo) {
        if (strcmp(atual->valor, texto) == 0) {
            pthread_mutex_unlock(&mutexBuffer);
            return atual;
        }
    }
    pthread_mutex_unlock(&mutexBuffer);
    return NULL;
}

void *removerAntigos(void *arg) {
  while(1){
    pthread_mutex_lock(&mutexBuffer);
    No* atual = cabeca;
    No* anterior = NULL;
    struct timespec proxima, agora;
    clock_gettime(CLOCK_MONOTONIC_RAW, &agora);
    clock_gettime(CLOCK_MONOTONIC_RAW, &proxima);

    while (atual != NULL && (agora.tv_sec - atual->execucao.tv_sec) < 30) {
        anterior = atual;
        atual = atual->proximo;
    }

    if (atual == NULL){
      pthread_mutex_unlock(&mutexBuffer);
      return;
    } 

    if (anterior == NULL) {
        cabeca = atual->proximo;
    } else {
        anterior->proximo = atual->proximo;
    }

    free(atual->valor);
    free(atual);
    
    pthread_mutex_unlock(&mutexBuffer);

    proxima.tv_nsec += MSCLEAN * 1000000L;
    if (proxima.tv_nsec >= 1000000000L) {
         proxima.tv_nsec -= 1000000000L;
            proxima.tv_sec += 1;
    }

    do {
         clock_gettime(CLOCK_MONOTONIC_RAW, &agora);
     } while ((agora.tv_sec < proxima.tv_sec) ||
              (agora.tv_sec == proxima.tv_sec &&
               agora.tv_nsec < proxima.tv_nsec));
  }
}

void zerarBuffer() {
    No* atual;
    while (cabeca != NULL) {
        atual = cabeca;
        cabeca = cabeca->proximo;
        free(atual->valor);
        free(atual);
    }
}

void finalizar(int sig) {
    zerarBuffer();
    exit(0);
}
//_________________________________________________________________________________________________

//Simulacao da planta//____________________________________________________________________________

double outAngle(){
  if (T <= 0) {
  return 50;
  }
  if (T < 20000) {
  return (50+T/400);
  }
  if (T < 30000) {
  return 100;
  }
  if (T < 50000) {
  return (100 - (T-30000)/250);
  }
  if (T < 70000) {
  return (20 + (T-50000)/1000);
  }
  if (T < 100000) {
  return(40+20*cos((T-70000)*2*M_PI/10000));
  }
  return 100;
}

void iniciar(){
  inAngle = 50.0;
  level   = 0.4;
  MAX     = 100;
  delta   = 0.0;
  zerarBuffer();
  ligado  = true;
  T = 0;
  x = 0;
}

void *plant(void *arg){
    double dT = 0;
    struct timespec antigo, agora;
    clock_gettime(CLOCK_MONOTONIC_RAW, &antigo);
    SDL_Event e;
    while(1){
	if(SDL_PollEvent(&e) != 0){
	  if(e.type == SDL_QUIT){
	    finalizar(0);
	  }
	}
        if(ligado && dT >= 10){
	    pthread_mutex_lock(&mutexGraph);
            if (delta > 0) {
            if (delta < 0.01*dT) {
		pthread_mutex_lock(&mutexAngle);
                inAngle = inAngle+delta;
		pthread_mutex_unlock(&mutexAngle);
		pthread_mutex_lock(&mutexDelta);
                delta = 0;
		pthread_mutex_unlock(&mutexDelta);
            }else{
		pthread_mutex_lock(&mutexAngle);
                inAngle = inAngle +0.01*dT;
		pthread_mutex_unlock(&mutexAngle);
		pthread_mutex_lock(&mutexDelta);
                delta -= 0.01*dT;
		pthread_mutex_unlock(&mutexDelta);
            }
            }else{
            if (delta > -0.01*dT) {
		pthread_mutex_lock(&mutexAngle);
                inAngle = inAngle+delta;
		pthread_mutex_unlock(&mutexAngle);
		pthread_mutex_lock(&mutexDelta);
                delta = 0;
		pthread_mutex_unlock(&mutexDelta);
            }else{
		pthread_mutex_lock(&mutexAngle);
                inAngle = inAngle - 0.01*dT;
		pthread_mutex_unlock(&mutexAngle);
		pthread_mutex_lock(&mutexDelta);
                delta += 0.01*dT;
		pthread_mutex_unlock(&mutexDelta);
            }
            
            }
            double influx = 1*sin(M_PI/2*inAngle/100);
	    pthread_mutex_lock(&mutexMax);
            ouAngle = (double)(outAngle());
            double outflux = (MAX/100)*(level/1.25+0.2)*sin(M_PI/2*ouAngle/100);
	    pthread_mutex_unlock(&mutexMax);
            level = level+0.00002*dT*(influx - outflux);
            antigo = agora;
	    T += dT;
	    pthread_mutex_unlock(&mutexGraph);
        }
        clock_gettime(CLOCK_MONOTONIC_RAW, &agora);
        dT = (agora.tv_sec-antigo.tv_sec)*1000 + (agora.tv_nsec-antigo.tv_nsec)/1000000;
    }
}

//_________________________________________________________________________________________________

int main(int argc, char *argv[]) {
  Tdataholder *data = datainit(1280,480,500,110,45,0,0);
  if (!XInitThreads()) {
        fprintf(stderr, "Falha ao inicializar Xlib para uso com threads\n");
        return EXIT_FAILURE;
    }
  signal(SIGINT, finalizar);
  if(argc!=2){
    printf("Uso: ./server <porta>\n");
    exit(1);
  }else{
    printf("Abrindo na porta: %s\n", argv[1]);
  }
  int sock;
  struct sockaddr_in echoserver;
  struct sockaddr_in echoclient;
  char buffer[BUFFSIZE];
  unsigned int clientlen, serverlen;
  int received = 0;

  pthread_t threadPlanta, threadLimpar, threadGrafico;
  
  /* Create the UDP socket */
  if ((sock = socket(PF_INET, SOCK_DGRAM, IPPROTO_UDP)) < 0) {
    Die("Failed to create socket");
  }
  /* Construct the server sockaddr_in structure */
  memset(&echoserver, 0, sizeof(echoserver));       /* Clear struct */
  echoserver.sin_family = AF_INET;                  /* Internet/IP */
  echoserver.sin_addr.s_addr = htonl(INADDR_ANY);   /* Any IP address */
  echoserver.sin_port = htons(atoi(argv[1]));                /* server port */
  
  /* Bind the socket */
  serverlen = sizeof(echoserver);
  if (bind(sock, (struct sockaddr *) &echoserver, serverlen) < 0) {
    Die("Failed to bind server socket");
  }
  
  int iret1, iret2, iret3;
  
   iret1 = pthread_create( &threadPlanta, NULL, plant, NULL);
	     if(iret1)
	     {
	         printf("Error - pthread_create() return code: %d\n",iret1);
	         exit(EXIT_FAILURE);
	     }
    iret2 = pthread_create( &threadLimpar, NULL, removerAntigos, NULL);
	     if(iret2)
	     {
	         printf("Error - pthread_create() return code: %d\n",iret2);
	         exit(EXIT_FAILURE);
	     }
    iret3 = pthread_create( &threadGrafico, NULL, grafico, data);
	     if(iret3)
	     {
	         printf("Error - pthread_create() return code: %d\n",iret3);
	         exit(EXIT_FAILURE);
	     }
  while (1) {
    
    /* Receive a message from the client */
    clientlen = sizeof(echoclient);
    if ((received = recvfrom(sock, buffer, BUFFSIZE, 0,
			     (struct sockaddr *) &echoclient,
			     &clientlen)) < 0) {
      Die("Failed to receive message");
    }
    buffer[received] = '\0';
    //Verifica se comando nao e duplicado (30 segundos)
    bool novoComando = true;
    int idComando = 0;
    if (contemDuplicata(buffer) != NULL){ //Apenas reenviar confirmacao para o cliente
      novoComando = false;
      printf("Comando duplicado: %s\n", buffer);
    } //Novo comando (pode ser processado)
            if(strncmp(buffer, "OpenValve#", 10) == 0){
        //Abrir valvula
        idComando = 1;
      }else if(strncmp(buffer, "CloseValve#", 11) == 0){
        //Fechar valvula
        idComando = 2;
      }else if(strncmp(buffer, "SetMax#", 7) == 0){
        //set maximo
        idComando = 3;
      }else if(strncmp(buffer, "GetLevel!", 9) == 0){
        //Pegar nivel
        idComando = 4;
      }else if(strncmp(buffer, "CommTest!", 9) == 0){
        //Teste de comunicacao
        idComando = 5;
      }else if(strncmp(buffer, "Start!", 6) == 0){
        //Start
        idComando = 6;
      }
    char resposta[BUFFSIZE];
    int tamRes = 1;
    char *seq_str;
    char *aux1;
    char *value_str;
    char numStr[4];
    long int seq, value;
    switch(idComando){
      case 0:
        strcpy(resposta, "Err!");
        tamRes = 5;
      break;
      case 6:
        strcpy(resposta, "Start#OK!");
        iniciar();
        tamRes = 10;
      break;
      case 5:
        strcpy(resposta, "Comm#OK!");
        tamRes = 9;
      break;
      case 4:
        sprintf(numStr, "%d", (int)round(level*100));
        sprintf(resposta, "%s%s%s", "Level#", numStr, "!");
        tamRes = 7 + strlen(numStr);
      break;
      case 3:
        value_str = strtok(buffer, "#");
        value_str = strtok(NULL, "!");
        value = atoi(value_str);
        if(value >= 0 && value <= 100){
	  pthread_mutex_lock(&mutexMax);
          MAX = value;
	  pthread_mutex_unlock(&mutexMax);
          sprintf(resposta, "%s%s%s", "Max#", value_str, "!");
          tamRes = 5 + strlen(value_str);
        }
      break;
      case 2:
	if(novoComando){
	  inserir(buffer);
	}
	seq_str = strtok(buffer, "#");
	if(seq_str != NULL) {
	  seq_str = strtok(NULL, "#");
	  if(seq_str != NULL) {
	    value_str = strtok(NULL, "!");
	    //seq = atoi(seq_str);
	    if(value_str != NULL) {
	      value = atoi(value_str);
	      if (novoComando){
		pthread_mutex_lock(&mutexDelta);
		delta -= value;
		pthread_mutex_unlock(&mutexDelta);
	      }
	      sprintf(resposta, "%s%s%s", "Close#", seq_str, "!");
	      tamRes = 7 + strlen(seq_str);
	    }
	  }
	}
      break;
      case 1:
	if(novoComando){
	  inserir(buffer);
	}
        seq_str = strtok(buffer, "#");
	if(seq_str != NULL) {
	  seq_str = strtok(NULL, "#");
	  if(seq_str != NULL) {
	    value_str = strtok(NULL, "!");
	    //seq = atoi(seq_str);
	    if(value_str != NULL) {
	      value = atoi(value_str);
	      if (novoComando){
		pthread_mutex_lock(&mutexDelta);
		delta += value;
		pthread_mutex_unlock(&mutexDelta);
	      }
	      sprintf(resposta, "%s%s%s", "Open#", seq_str, "!");
	      tamRes = 6 + strlen(seq_str);
	    }
	  }
	}
      break;
    }
    
    /* Send the message back to client */
    sendto(sock, resposta, tamRes, 0, (struct sockaddr *) &echoclient, sizeof(echoclient));
  }
}


