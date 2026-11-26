#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h> 
#include <math.h>



void merge(int *A, int pos1, int pos2, int end){ 
    int size = end - pos1 + 1;
    int* mergevec;
    mergevec = (int*) malloc(size*sizeof(1));
    int i = pos1, j = pos2; int pos = 0;
    while(i < pos2 && j <= end){
        if(A[i] < A[j] || A[i] == A[j]){
            mergevec[pos] = A[i];
            i++;pos++;
        }
        else{
            mergevec[pos] = A[j];
            j++;pos++;
        }
    }
    if(i >= pos2){
        while(j <= end){
            mergevec[pos] = A[j];
            pos++; j++;
        }
    }
    else if(j > end){
        while(i < pos2){
            mergevec[pos] = A[i];
            pos++; i++;
        }
    }
    i = pos1;
    while(i <= end){
        A[i] = mergevec[i - pos1];
        i++;
    }
    free(mergevec);
};

void sort(int *A, int ini, int fim, int n){
    if(n == 1){
        return;
    }
    int meio = ini + n/2 -1;
    sort(A, ini, meio, meio-ini+1);
    sort(A, meio+1, fim, fim - meio);
    if(A[meio] > A[meio+1]){
        merge(A, ini, meio+1, fim);
    }
}

int main(){
    int teste[] = {15,14,13,12,11,10,9,8,7,6,5,4,3,2,1};
    sort(teste, 0, 14, 15);
    int i = 0;
    while(i < 15){
        printf("A[%d] = %d \n",i, teste[i]);
        i++;
    }
    return 0;
}
