// Cubo 3D SÓLIDO (caras rellenas) que gira y rebota — Nivel 1: flat shading.
//
// Sobre cube.c agrega:
//  - Caras rellenas con fill_triangle (cada scanline = 1 comando color()).
//  - BACKFACE CULLING: se calcula el área con signo del triángulo proyectado;
//    si la cara mira para atrás se descarta. En un objeto CONVEXO (el cubo) esto
//    es exacto y gratis: las caras visibles nunca se tapan entre sí, así que NO
//    hace falta ni ordenar (painter's) ni Z-buffer.
//  - Borrado con UN solo rectángulo de fondo sobre la posición anterior.
//
// Compilar:  ccrisc -o cube_solid.s lib/rrm.c examples/cube_solid.c
void main(void) {
    int vx[8]; int vy[8]; int vz[8];        // vértices (Q7, se van rotando)
    int sx[8]; int sy[8];                   // proyección en pantalla
    int fq0[6]; int fq1[6]; int fq2[6]; int fq3[6];  // 6 caras (quads)
    int fcol[6];                            // color por cara
    // Estado en MEMORIA (no en registros) para dejar registros libres al hacer
    // inline de fill_triangle:
    //   [0]=cx [1]=cy [2]=dvx [3]=dvy   [4..7]= bounding box previo (x0,y0,x1,y1)
    int st[8];
    int i;

    // --- vértices del cubo (±50 mundo -> ±6400 en Q7) ---
    vx[0]=0-6400; vy[0]=0-6400; vz[0]=0-6400;
    vx[1]=6400;   vy[1]=0-6400; vz[1]=0-6400;
    vx[2]=6400;   vy[2]=6400;   vz[2]=0-6400;
    vx[3]=0-6400; vy[3]=6400;   vz[3]=0-6400;
    vx[4]=0-6400; vy[4]=0-6400; vz[4]=6400;
    vx[5]=6400;   vy[5]=0-6400; vz[5]=6400;
    vx[6]=6400;   vy[6]=6400;   vz[6]=6400;
    vx[7]=0-6400; vy[7]=6400;   vz[7]=6400;

    // --- 6 caras, cada una 4 vértices con giro consistente hacia afuera ---
    fq0[0]=4; fq1[0]=5; fq2[0]=6; fq3[0]=7;   // frente (z+)
    fq0[1]=0; fq1[1]=3; fq2[1]=2; fq3[1]=1;   // atrás  (z-)
    fq0[2]=1; fq1[2]=2; fq2[2]=6; fq3[2]=5;   // derecha (x+)
    fq0[3]=0; fq1[3]=4; fq2[3]=7; fq3[3]=3;   // izquierda (x-)
    fq0[4]=0; fq1[4]=1; fq2[4]=5; fq3[4]=4;   // abajo (y-)
    fq0[5]=3; fq1[5]=7; fq2[5]=6; fq3[5]=2;   // arriba (y+)

    fcol[0]=3840;  // 0xF00 rojo
    fcol[1]=240;   // 0x0F0 verde
    fcol[2]=15;    // 0x00F azul
    fcol[3]=4080;  // 0xFF0 amarillo
    fcol[4]=3855;  // 0xF0F magenta
    fcol[5]=255;   // 0x0FF cyan

    // TAMAÑO DEL CUBO: lo fija la distancia focal del paso 4 (la constante 75).
    // Súbela para agrandarlo, bájala para achicarlo — y ajusta a la vez los
    // límites de rebote del paso 3, que tienen que dejarle sitio para entrar
    // entero. Con 75 el cubo ocupa ~40x40 px de los 320x240 del framebuffer.
    st[0]=160; st[1]=120; st[2]=2; st[3]=1;
    st[4]=140; st[5]=100; st[6]=180; st[7]=140;   // bbox inicial a borrar

    while (1) {
        // 0) una iteración por frame real: sin esto el cubo gira a
        //    cientos de vueltas por segundo y el borrado parpadea.
        wait_vsync();

        // 1) borrar el cubo anterior: UN rectángulo con su bounding box exacto
        color(st[4], st[5], st[6] - st[4], st[7] - st[5], 0);

        // 2) rotar cada vértice (Y luego X) por un ángulo fijo (Q14 ~2°)
        for (i = 0; i < 8; i = i + 1) {
            int x = vx[i]; int y = vy[i]; int z = vz[i];
            int nx = (x * 16374 - z * 572) >> 14;
            int nz = (x * 572 + z * 16374) >> 14;
            x = nx; z = nz;
            int ny = (y * 16374 - z * 572) >> 14;
            nz     = (y * 572 + z * 16374) >> 14;
            y = ny; z = nz;
            vx[i] = x; vy[i] = y; vz[i] = z;
        }

        // 3) rebote del centro. El cubo mide ~±21 px, pero la perspectiva lo
        //    engorda hasta ~±26 según qué vértices queden cerca de la cámara,
        //    así que los límites reservan 30 px de margen. El centro recorre
        //    260 px en X y 180 en Y de los 320x240 del framebuffer.
        st[0] = st[0] + st[2];
        st[1] = st[1] + st[3];
        if (st[0] < 30)  st[2] = 2;
        if (st[0] > 290) st[2] = 0 - 2;
        if (st[1] < 30)  st[3] = 1;
        if (st[1] > 210) st[3] = 0 - 1;

        // 4) proyección en perspectiva + bounding box real.
        // Va en un bloque para que bx0..by1 liberen sus registros antes de dibujar.
        {
            int bx0 = 9999; int bx1 = 0 - 9999;
            int by0 = 9999; int by1 = 0 - 9999;
            for (i = 0; i < 8; i = i + 1) {
                int wz = vz[i] >> 7;
                int denom = 250 + wz;
                int px = st[0] + ((vx[i] >> 7) * 75) / denom;
                int py = st[1] + ((vy[i] >> 7) * 75) / denom;
                sx[i] = px; sy[i] = py;
                if (px < bx0) bx0 = px;
                if (px > bx1) bx1 = px;
                if (py < by0) by0 = py;
                if (py > by1) by1 = py;
            }
            // recortar a pantalla (color() no admite coordenadas negativas)
            if (bx0 < 0) bx0 = 0;
            if (by0 < 0) by0 = 0;
            if (bx1 > 319) bx1 = 319;
            if (by1 > 239) by1 = 239;
            st[4] = bx0; st[5] = by0; st[6] = bx1; st[7] = by1;
        }

        // 5) dibujar las caras visibles (backface culling por área con signo)
        for (i = 0; i < 6; i = i + 1) {
            int a = fq0[i]; int b = fq1[i]; int c = fq2[i];
            if (((sx[b]-sx[a]) * (sy[c]-sy[a]) - (sx[c]-sx[a]) * (sy[b]-sy[a])) < 0) {
                fill_triangle(sx[a],sy[a], sx[b],sy[b], sx[c],sy[c], fcol[i]);
                b = fq3[i];   // reusamos b como 4to vértice (ahorra un registro)
                fill_triangle(sx[a],sy[a], sx[c],sy[c], sx[b],sy[b], fcol[i]);
            }
        }

        // (Aquí había un bucle de retardo porque la FIFO llena descartaba
        // comandos en silencio. Ya no hace falta: la CPU se congela cuando la
        // FIFO está llena y reintenta, así que no se pierde ningún dibujo.
        // El ritmo lo marca el wait_vsync() del paso 0.)
    }
}
