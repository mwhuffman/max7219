###########################################################################
#
#
#
###########################################################################

import math
import framebuf
from time import sleep, sleep_ms, ticks_ms, ticks_diff, ticks_add

NUM_OF_MATRIX = 4

PACMAN_FRAME_MS = 60       # time per 1px step; lower = faster
PACMAN_MOUTH_EVERY = 1     # px per mouth-frame change; higher = slower chomp
INVADER_FRAME_MS = 180     # time per wiggle frame

RIGHT = 1
LEFT  = -1
UP    = 1
DOWN  = -1
 
class matrix:
 
    def __init__(self, display):
        
        self.display = display
        
    def _dec2bin(self, value):
        
        return f'{value:0{8}b}'
            
    def render_kana(self, kana):
        
        for rows in range(0, 8, 1):
            for row in range (0, 8, 1):
                for col in range ( 7, -1, -1):
                    # print(f"row: {row} col: {col} v: {int(pacman_sp[0][row])}")
                    bin_str = self._dec2bin(kana[row])
                    self.display.pixel(rows - row, 7 - col, int(bin_str[col]))
                    # remove the light trail behind it
                    self.display.vline(rows - 9, 0, 8, 0)
                    self.display.show()
 
    # https://github.com/mcauser/micropython-pcd8544/blob/master/examples/sine_wave.py
    def draw_sin(self, display, amplitude, freq, phase, yoffset=24):
        for i in range(freq):
            y = int((math.sin((i + phase) * 0.017453) * amplitude) + yoffset)
            x = int((84 / freq) * i)
            self.display.pixel(x, y, 1)
            if (x > 32):
                break
            # print(f"x: {x} y: {y}")
    
    def draw_cos(display, amplitude, freq, phase, yoffset=24):
        for i in range(freq):
            y = int((math.cos((i + phase) * 0.017453) * amplitude) + yoffset)
            x = int((84 / freq) * i)
            self.display.pixel(x, y, 1)
            if ( x > 32):
                    break;
            # print(f"x: {x} y: {y}")
    
    def _build_sprite(self, byte_cols, lsb_top=False):
        # Each source byte is one sprite column; byte index c sits at local
        # x = 7 - c. Bit (7 - y) of the byte is row y, or bit y if lsb_top
        # (invaders use that orientation, pacman does not).
        buf = bytearray(8)
        for c in range(8):
            byte = byte_cols[c]
            for y in range(8):
                bit = y if lsb_top else 7 - y
                if (byte >> bit) & 1:
                    buf[y] |= 1 << c
        return framebuf.FrameBuffer(buf, 8, 8, framebuf.MONO_HLSB)

    def _pace(self, deadline, frame_ms):
        # Fixed frame rate: sleep only the time left in this frame, so draw
        # and SPI time don't add jitter. Returns the next deadline.
        deadline = ticks_add(deadline, frame_ms)
        wait = ticks_diff(deadline, ticks_ms())
        if wait > 0:
            sleep_ms(wait)
        return deadline

    def invader(self, frames, cycles=4, frame_ms=INVADER_FRAME_MS, x=12):
        # Hold the invader in place and cycle its frames (tentacle wiggle).
        sprites = [self._build_sprite(f, lsb_top=True) for f in frames]
        deadline = ticks_ms()
        for _ in range(cycles):
            for s in sprites:
                self.display.fill(0)
                self.display.blit(s, x, 0)
                self.display.show()  # once per frame
                deadline = self._pace(deadline, frame_ms)

    def pacman(self, pacman_sp):

        self.clear()

        # pre-render each mouth frame once (no per-pixel work in the loop)
        sprites = [self._build_sprite(f) for f in pacman_sp]
        n = len(sprites)
        dots = [3, 8 + 3, 16 + 3, 24 + 3]

        deadline = ticks_ms()
        for head in range(0, 40):
            # full redraw each frame: no light trail to clean up
            self.display.fill(0)
            for dx in dots:
                if head < dx + 2:
                    self.display.rect(dx, 3, 2, 2, 1)
            self.display.blit(sprites[(head // PACMAN_MOUTH_EVERY) % n], head - 7, 0)
            self.display.show()  # once per frame
            deadline = self._pace(deadline, PACMAN_FRAME_MS)

    def clear(self):
 
        self.display.fill(0)
        self.display.show()
        sleep(0.5)
 
    def text(self, my_str):
 
        self.display.fill(0)
        self.display.text(my_str,0,0,1)
        self.display.show()
        sleep(1)
 
    def text_blink(self, my_str, times):
 
        for x in range(times):
                       
            self.display.text(my_str,0,0,1)
            self.display.show()
            sleep(0.3)
 
            self.clear()
            sleep(0.1)
 
    def text_scroll(self, my_str):
 
        self.length = len(my_str)
        self.column = (self.length * 8)
 
        self.clear()
 
        for x in range(8 * NUM_OF_MATRIX, -self.column, -1):
                       
            self.display.fill(0)
            self.display.text(my_str,x,0,1)
            self.display.show()
            sleep(0.1)
            
    def matrix_scroll(self, direction, count = 1):
        
        for x in range(count):
            for i in range(8):
                self.display.scroll(direction,0)
            
                # clean up light trail
                if (direction == LEFT):
                    self.display.vline(31 - i, 0, 8, 0)
                if ( direction == RIGHT):
                    self.display.vline(i, 0, 8, 0)
                
                self.display.show()
                sleep(0.1)