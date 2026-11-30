// rrm.c — librería estándar de gráficos del Retro RISC Machine.
//
// Se construye ENCIMA del único intrínseco de hardware, color(x,y,w,h,c), que
// emite la instrucción `color` de la GPU. Todo lo de aquí es C normal: se
// compila JUNTO con tu programa y solo se incluye lo que uses.
//
//   ccrisc -o game.s lib/rrm.c game.c
//
// Intrínsecos que provee el compilador (no están aquí): color(), wait_vsync(), halt().

// -------- utilidades --------
int iabs(int v) {
    if (v < 0) return 0 - v;
    return v;
}

// -------- primitivas de dibujo --------

// Rectángulo relleno en (x,y) de tamaño (w+1) x (h+1), color RGB444.
void draw_rect(int x, int y, int w, int h, int c) {
    color(x, y, w, h, c);
}

// Un pixel.
void pixel(int x, int y, int c) {
    color(x, y, 0, 0, c);
}

// Línea horizontal de `len` pixeles.
void hline(int x, int y, int len, int c) {
    color(x, y, len - 1, 0, c);
}

// Línea vertical de `len` pixeles.
void vline(int x, int y, int len, int c) {
    color(x, y, 0, len - 1, c);
}

// Llena toda la pantalla (320x240).
void fill_screen(int c) {
    color(0, 0, 319, 239, c);
}

// Triángulo RELLENO por scanlines.
//
// Clave: cada línea horizontal del relleno es UN solo comando color() que la GPU
// pinta entera. Un triángulo de altura H = ~H comandos (no H*W). Por eso rellenar
// sale más barato que dibujar el contorno con Bresenham (1 comando por pixel).
//
// Para cada scanline se intersecan las 3 aristas y se pinta de minx a maxx.
void fill_triangle(int x0, int y0, int x1, int y1, int x2, int y2, int c) {
    int ymin = y0; if (y1 < ymin) ymin = y1; if (y2 < ymin) ymin = y2;
    int ymax = y0; if (y1 > ymax) ymax = y1; if (y2 > ymax) ymax = y2;
    if (ymin < 0) ymin = 0;
    if (ymax > 239) ymax = 239;

    int y = ymin;
    while (y <= ymax) {
        int minx = 99999;
        int maxx = 0 - 99999;
        int xx;
        // arista 0-1 (se saltea si es horizontal: no aporta intersección)
        if (y0 != y1 && ((y >= y0 && y <= y1) || (y >= y1 && y <= y0))) {
            xx = x0 + (y - y0) * (x1 - x0) / (y1 - y0);
            if (xx < minx) minx = xx;
            if (xx > maxx) maxx = xx;
        }
        // arista 1-2
        if (y1 != y2 && ((y >= y1 && y <= y2) || (y >= y2 && y <= y1))) {
            xx = x1 + (y - y1) * (x2 - x1) / (y2 - y1);
            if (xx < minx) minx = xx;
            if (xx > maxx) maxx = xx;
        }
        // arista 2-0
        if (y2 != y0 && ((y >= y2 && y <= y0) || (y >= y0 && y <= y2))) {
            xx = x2 + (y - y2) * (x0 - x2) / (y0 - y2);
            if (xx < minx) minx = xx;
            if (xx > maxx) maxx = xx;
        }
        if (minx < 0) minx = 0;
        if (maxx > 319) maxx = 319;
        if (minx <= maxx) color(minx, y, maxx - minx, 0, c);   // span = 1 comando
        y = y + 1;
    }
}

// Línea de cualquier ángulo (Bresenham). Pinta con color() directo (en vez de
// pixel()) para no apilar otra capa de inline en máquinas con pocos registros.
void line(int x0, int y0, int x1, int y1, int c) {
    int dx = iabs(x1 - x0);
    int dy = iabs(y1 - y0);
    int sx = 0 - 1;
    if (x0 < x1) sx = 1;
    int sy = 0 - 1;
    if (y0 < y1) sy = 1;
    int err = dx - dy;
    while (1) {
        color(x0, y0, 0, 0, c);
        if (x0 == x1 && y0 == y1) return;
        int e2 = err * 2;
        if (e2 > 0 - dy) { err = err - dy; x0 = x0 + sx; }
        if (e2 < dx)     { err = err + dx; y0 = y0 + sy; }
    }
}
