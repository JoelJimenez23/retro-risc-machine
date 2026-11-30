// Cubo 3D wireframe que gira y rebota por la pantalla (estilo DVD, pero en 3D).
//
// - 8 vértices en punto fijo Q7 (coordenadas del mundo x128).
// - Cada frame se rotan por un ángulo fijo alrededor de los ejes Y y X
//   (rotación incremental con constantes Q14: cos≈16374, sin≈572 ≈ 2°).
// - Proyección en perspectiva usando la división por hardware.
// - El centro rebota contra los bordes como el logo de DVD.
// - Se borran las 12 aristas viejas y se dibujan las nuevas (sin doble buffer).
//
// Compilar:  ccrisc -o cube.s lib/rrm.c examples/cube.c
void main(void) {
    int vx[8]; int vy[8]; int vz[8];   // vértices actuales (Q7, se van rotando)
    int sx[8]; int sy[8];              // proyección en pantalla (frame actual)
    int px[8]; int py[8];              // proyección previa (para borrar)
    int e0[12]; int e1[12];            // aristas (pares de índices de vértice)
    int i;

    // --- vértices base de un cubo (±50 mundo -> ±6400 en Q7) ---
    vx[0]=0-6400; vy[0]=0-6400; vz[0]=0-6400;
    vx[1]=6400;   vy[1]=0-6400; vz[1]=0-6400;
    vx[2]=6400;   vy[2]=6400;   vz[2]=0-6400;
    vx[3]=0-6400; vy[3]=6400;   vz[3]=0-6400;
    vx[4]=0-6400; vy[4]=0-6400; vz[4]=6400;
    vx[5]=6400;   vy[5]=0-6400; vz[5]=6400;
    vx[6]=6400;   vy[6]=6400;   vz[6]=6400;
    vx[7]=0-6400; vy[7]=6400;   vz[7]=6400;

    // --- 12 aristas ---
    e0[0]=0;  e1[0]=1;  e0[1]=1;  e1[1]=2;  e0[2]=2;  e1[2]=3;  e0[3]=3;  e1[3]=0;
    e0[4]=4;  e1[4]=5;  e0[5]=5;  e1[5]=6;  e0[6]=6;  e1[6]=7;  e0[7]=7;  e1[7]=4;
    e0[8]=0;  e1[8]=4;  e0[9]=1;  e1[9]=5;  e0[10]=2; e1[10]=6; e0[11]=3; e1[11]=7;

    for (i = 0; i < 8; i = i + 1) { px[i] = 0; py[i] = 0; }

    int cx = 160; int cy = 120;   // centro del cubo en pantalla
    int dvx = 2;  int dvy = 1;    // velocidad de rebote

    while (1) {
        // 0) una iteración por frame real: sin esto el cubo gira a
        //    cientos de vueltas por segundo y el borrado parpadea.
        wait_vsync();

        // 1) borrar el cubo del frame anterior
        for (i = 0; i < 12; i = i + 1) {
            line(px[e0[i]], py[e0[i]], px[e1[i]], py[e1[i]], 0);
        }

        // 2) rotar cada vértice (Y luego X) por el ángulo fijo
        for (i = 0; i < 8; i = i + 1) {
            int x = vx[i]; int y = vy[i]; int z = vz[i];
            int nx = (x * 16374 - z * 572) >> 14;   // rot Y
            int nz = (x * 572 + z * 16374) >> 14;
            x = nx; z = nz;
            int ny = (y * 16374 - z * 572) >> 14;   // rot X
            nz     = (y * 572 + z * 16374) >> 14;
            y = ny; z = nz;
            vx[i] = x; vy[i] = y; vz[i] = z;
        }

        // 3) rebote del centro
        cx = cx + dvx; cy = cy + dvy;
        if (cx < 45)  dvx = 2;
        if (cx > 275) dvx = 0 - 2;
        if (cy < 45)  dvy = 1;
        if (cy > 195) dvy = 0 - 1;

        // 4) proyección en perspectiva (FOV=300, cámara a 250)
        for (i = 0; i < 8; i = i + 1) {
            int wx = vx[i] >> 7;   // Q7 -> mundo
            int wy = vy[i] >> 7;
            int wz = vz[i] >> 7;
            int denom = 250 + wz;
            sx[i] = cx + (wx * 150) / denom;
            sy[i] = cy + (wy * 150) / denom;
        }

        // 5) dibujar el cubo nuevo (verde)
        for (i = 0; i < 12; i = i + 1) {
            line(sx[e0[i]], sy[e0[i]], sx[e1[i]], sy[e1[i]], 240);
        }

        // 6) guardar la proyección actual para borrarla el próximo frame
        for (i = 0; i < 8; i = i + 1) { px[i] = sx[i]; py[i] = sy[i]; }

        // 7) ritmo
        int d = 0;
        while (d < 1200) { d = d + 1; }
    }
}
