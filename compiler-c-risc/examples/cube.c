// Wireframe 3D cube that spins and bounces around the screen (DVD style, but 3D).
//
// - 8 vertices in Q7 fixed point (world coordinates x128).
// - Every frame they are rotated by a fixed angle around the Y and X axes
//   (incremental rotation with Q14 constants: cos≈16374, sin≈572 ≈ 2°).
// - Perspective projection using the hardware divider.
// - The center bounces off the edges like the DVD logo.
// - The 12 old edges are erased and the new ones drawn (no double buffer).
//
// Compile:  ccrisc -o cube.s lib/rrm.c examples/cube.c
void main(void) {
    int vx[8]; int vy[8]; int vz[8];   // current vertices (Q7, rotated over time)
    int sx[8]; int sy[8];              // on-screen projection (current frame)
    int px[8]; int py[8];              // previous projection (to erase it)
    int e0[12]; int e1[12];            // edges (pairs of vertex indices)
    int i;

    // --- base vertices of a cube (±50 world -> ±6400 in Q7) ---
    vx[0]=0-6400; vy[0]=0-6400; vz[0]=0-6400;
    vx[1]=6400;   vy[1]=0-6400; vz[1]=0-6400;
    vx[2]=6400;   vy[2]=6400;   vz[2]=0-6400;
    vx[3]=0-6400; vy[3]=6400;   vz[3]=0-6400;
    vx[4]=0-6400; vy[4]=0-6400; vz[4]=6400;
    vx[5]=6400;   vy[5]=0-6400; vz[5]=6400;
    vx[6]=6400;   vy[6]=6400;   vz[6]=6400;
    vx[7]=0-6400; vy[7]=6400;   vz[7]=6400;

    // --- 12 edges ---
    e0[0]=0;  e1[0]=1;  e0[1]=1;  e1[1]=2;  e0[2]=2;  e1[2]=3;  e0[3]=3;  e1[3]=0;
    e0[4]=4;  e1[4]=5;  e0[5]=5;  e1[5]=6;  e0[6]=6;  e1[6]=7;  e0[7]=7;  e1[7]=4;
    e0[8]=0;  e1[8]=4;  e0[9]=1;  e1[9]=5;  e0[10]=2; e1[10]=6; e0[11]=3; e1[11]=7;

    for (i = 0; i < 8; i = i + 1) { px[i] = 0; py[i] = 0; }

    int cx = 160; int cy = 120;   // cube center on screen
    int dvx = 2;  int dvy = 1;    // bounce velocity

    while (1) {
        // 0) one iteration per real frame: without this the cube spins
        //    hundreds of turns per second and the erase flickers.
        wait_vsync();

        // 1) erase the previous frame's cube
        for (i = 0; i < 12; i = i + 1) {
            line(px[e0[i]], py[e0[i]], px[e1[i]], py[e1[i]], 0);
        }

        // 2) rotate every vertex (Y then X) by the fixed angle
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

        // 3) bounce the center
        cx = cx + dvx; cy = cy + dvy;
        if (cx < 45)  dvx = 2;
        if (cx > 275) dvx = 0 - 2;
        if (cy < 45)  dvy = 1;
        if (cy > 195) dvy = 0 - 1;

        // 4) perspective projection (FOV=300, camera at 250)
        for (i = 0; i < 8; i = i + 1) {
            int wx = vx[i] >> 7;   // Q7 -> world
            int wy = vy[i] >> 7;
            int wz = vz[i] >> 7;
            int denom = 250 + wz;
            sx[i] = cx + (wx * 150) / denom;
            sy[i] = cy + (wy * 150) / denom;
        }

        // 5) draw the new cube (green)
        for (i = 0; i < 12; i = i + 1) {
            line(sx[e0[i]], sy[e0[i]], sx[e1[i]], sy[e1[i]], 240);
        }

        // 6) save the current projection to erase it next frame
        for (i = 0; i < 8; i = i + 1) { px[i] = sx[i]; py[i] = sy[i]; }

        // 7) pacing
        int d = 0;
        while (d < 1200) { d = d + 1; }
    }
}
