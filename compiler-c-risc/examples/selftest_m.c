// Autotest de la extensión RV32M (mul / div / rem) sobre el hardware.
//
// Las unidades son MULTICICLO y congelan la CPU con `stall`, así que este
// programa también ejerce el camino de stall: PC congelado, escritura del banco
// de registros retenida, y la imem síncrona manteniendo la instrucción.
//
// Salida: una rejilla de 16 casillas de 40x40 en el borde superior, una por
// test. VERDE = pasa, ROJO = falla. El resto de la pantalla queda azul oscuro
// si TODOS pasan y magenta si alguno falla.
//
// Los operandos salen de un array para que el compilador no pueda plegarlos a
// una constante: lo que se comprueba es la unidad, no el codegen.
//
//   ccrisc -o selftest_m.s lib/rrm.c examples/selftest_m.c
void main(void) {
    int a[16]; int b[16]; int want[16]; int op[16];   // op: 0=mul 1=div 2=rem
    int i;
    int fails;
    int n;

    n = 14;

    a[0]=7;           b[0]=6;           want[0]=42;          op[0]=0;
    a[1]=0-7;         b[1]=6;           want[1]=0-42;        op[1]=0;
    a[2]=123456;      b[2]=789;         want[2]=97406784;    op[2]=0;
    a[3]=0-1000;      b[3]=0-1000;      want[3]=1000000;     op[3]=0;

    a[4]=100;         b[4]=7;           want[4]=14;          op[4]=1;
    a[5]=0-100;       b[5]=7;           want[5]=0-14;        op[5]=1;
    a[6]=100;         b[6]=0-7;         want[6]=0-14;        op[6]=1;
    a[7]=0-100;       b[7]=0-7;         want[7]=14;          op[7]=1;

    a[8]=100;         b[8]=7;           want[8]=2;           op[8]=2;
    a[9]=0-100;       b[9]=7;           want[9]=0-2;         op[9]=2;
    a[10]=100;        b[10]=0-7;        want[10]=2;          op[10]=2;
    a[11]=0-100;      b[11]=0-7;        want[11]=0-2;        op[11]=2;

    // casos especiales de la spec RISC-V
    a[12]=1;          b[12]=0;          want[12]=0-1;        op[12]=1;   // div por cero -> -1
    a[13]=5;          b[13]=0;          want[13]=5;          op[13]=2;   // rem por cero -> a

    fails = 0;
    for (i = 0; i < n; i = i + 1) {
        int got;
        if (op[i] == 0) { got = a[i] * b[i]; }
        if (op[i] == 1) { got = a[i] / b[i]; }
        if (op[i] == 2) { got = a[i] % b[i]; }

        if (got == want[i]) {
            draw_rect(i * 20, 0, 19, 19, 240);       // 0x0F0 verde
        } else {
            draw_rect(i * 20, 0, 19, 19, 3840);      // 0xF00 rojo
            fails = fails + 1;
        }
    }

    // Fondo: azul oscuro si todo pasa, magenta si algo falla.
    if (fails == 0) {
        draw_rect(0, 20, 319, 219, 1);               // 0x001
    } else {
        draw_rect(0, 20, 319, 219, 3855);            // 0xF0F
    }
}
