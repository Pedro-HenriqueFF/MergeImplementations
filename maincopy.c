#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h> 
#include <math.h>
#include <string.h>


//func de comparação
typedef int (*CompareFn)(const void *, const void *);

/*
já que estamos fazendo uma função genérica,
temos que dizer ao compilador como percorrer o array,
assim, cada acesso:
void *left = (unsigned char *)A + i * size; 
diz aonde estamos no vetor A 'manualmente', ou seja,
dizendo de onde começamos (no começo de A) + o quanto andamos ( a iteração atual + o tamanho de cada item)
o motivo pelo qual usamos unsigned char é pq chars ocupam exatamente 1 byte, ou seja,
nos coloca exatamente no começo do vetor
*/

//func de merge genérica
void merge(void *A, size_t pos1, size_t pos2, size_t end, size_t size, CompareFn cmp){ 
    size_t amount = end - pos1 + 1;
    unsigned char* mergevec = malloc(amount * size);
    if (mergevec == NULL) exit(EXIT_FAILURE); // nao inicializou
    size_t i = pos1, j = pos2, pos = 0;
    while(i < pos2 && j <= end){
        void *left = (unsigned char *)A + i * size; 
        void *right = (unsigned char *)A + j * size;
        if(cmp(left, right) <= 0){ //left é maior ou igual
            memcpy(mergevec + pos * size, left, size); i++; //função do c
            //memcpy recebe posição a ser preenchida, elemento, tamanho do elemento.
        }
        else{ // right é maior
            memcpy(mergevec + pos * size, right, size); j++;
        }
        pos++;
    }
    //copiando o resto que está na primeira ou segunda metade, se tiver faltado.
    while(i < pos2){
        void *faltando = (unsigned char *)A + i*size;
        memcpy(mergevec + pos * size, faltando, size);
        i++; pos++;
    }
    while (j <= end) { 
        void *faltando = (unsigned char *)A + j * size; 
        memcpy(mergevec + pos * size, faltando, size); 
        j++; pos++; 
    }
    for(i = pos1; i <= end; i++){
        memcpy((unsigned char *)A + i*size, mergevec + (i - pos1)*size, size);
    }
    free(mergevec);
}

//func de sort genérica
void sort(void *A, int ini, int fim, int size, CompareFn cmp){
    if(ini >= fim){
        return;
    }
    int meio = ini + (fim - ini)/2;
    sort(A, ini, meio, size, cmp);
    sort(A, meio+1, fim, size, cmp);
    void *left = (unsigned char *)A + meio * size; 
    void *right = (unsigned char *)A + (meio + 1) * size;
    if(cmp(left, right) > 0){ //otimização dos caras. 
        merge(A, ini, meio+1, fim, size, cmp);
    }
}

//func de comparar inteiros
int compare_int(const void *a, const void *b){
    int x = *(const int *) a; //a é um const void *a, const int * avisa o compilador que ali tem um int e o último * pega o valor nesse endereço.
    int y = *(const int *) b;
    if (x > y) return 1;
    if (x < y) return -1;
    return 0;     
}

//p outras comparaçoes só estruturar outras funcs de comparação.

int main(){
    int teste[] = {15,14,13,12,11,10,9,8,7,6,5,4,3,2,1};
    size_t n = sizeof(teste) / sizeof(teste[0]); //tamanho total do cara dividido pelo tamanho de um carinha 
    sort(teste, 0, n-1, sizeof(teste[0]), compare_int);
    int i = 0;
    //print genérico --> z indica size_t e u significa unsigned ints (>=0)
    for (size_t i = 0; i < n; i++) printf("A[%zu] = %d\n", i, teste[i]);
    return 0;
}
