// Plasma de bloques — campos de color que fluyen por toda la pantalla.
//
// El clásico de demoscene, adaptado a lo que esta máquina hace bien: en vez de
// calcular un color por píxel (76.800 por frame, imposible para la CPU), se
// pinta en bloques de 4x4 con un solo comando `color()` cada uno. Son 80x60 =
// 4.800 comandos por frame, y la GPU los rasteriza a 1 píxel/ciclo mientras la
// CPU ya va calculando el siguiente.
//
// Coste medido: ~50% del frame a 60 fps. Cubre los 320x240 completos y usa los
// 4096 colores del RGB444, que es donde luce el framebuffer de 12 bits.
//
// El color de cada bloque sale de sumar tres ondas desfasadas — horizontal,
// vertical y diagonal — y repartirlas entre R, G y B. Como cada canal mezcla un
// par distinto de ondas, los tres laten a ritmos diferentes y el resultado no
// se repite a simple vista.
//
// Compilar:  ccrisc -o plasma.s lib/rrm.c examples/plasma.c
void main(void) {
    int tab[256];          // tabla de ondas: un seno de 256 entradas, valores 0..15
    int t1; int t2; int t3;
    int x; int y;

    // --- generar la tabla ---
    // Sin funciones trigonométricas: se usa el MISMO oscilador incremental que
    // el cubo emplea para rotar. (s,c) es un vector unitario en Q14 que gira
    // 2*pi/256 radianes en cada paso, así que `s` recorre un seno exacto.
    // Las constantes son cos(2*pi/256)*16384 = 16379 y sen(2*pi/256)*16384 = 402.
    //
    // Va en un bloque propio para que s/c/ns liberen sus registros antes del
    // bucle principal, donde hacen falta.
    {
        int s; int c; int ns; int i;
        s = 0; c = 16384;
        for (i = 0; i < 256; i = i + 1) {
            ns = (s * 16379 + c * 402) >> 14;
            c  = (c * 16379 - s * 402) >> 14;
            s  = ns;
            tab[i] = (s >> 11) + 8;      // -16384..16383 -> 0..15
        }
    }

    // Fases de las tres ondas. Avanzan a ritmos distintos (1, 2 y 3 por frame):
    // al ser primos entre sí el patrón tarda muchísimo en repetirse.
    t1 = 0; t2 = 0; t3 = 0;

    while (1) {
        wait_vsync();                    // un frame de plasma por frame de vídeo

        for (y = 0; y < 60; y = y + 1) {
            for (x = 0; x < 80; x = x + 1) {
                // Tres ondas desfasadas. Los multiplicadores (3, 4, 2) fijan
                // cuántos ciclos completos entran en la pantalla: subirlos da un
                // plasma más apretado, bajarlos lo hace más suave y amplio.
                int a = tab[(x * 3 + t1) & 255];          // horizontal
                int b = tab[(y * 4 + t2) & 255];          // vertical
                int d = tab[(x * 2 + y * 2 + t3) & 255];  // diagonal

                // Cada canal mezcla un par distinto -> los tres laten desfasados.
                color(x << 2, y << 2, 3, 3,
                      (((a + b) >> 1) << 8) |
                      (((b + d) >> 1) << 4) |
                      ((a + d) >> 1));
            }
        }

        t1 = t1 + 1;
        t2 = t2 + 2;
        t3 = t3 + 3;
    }
}
