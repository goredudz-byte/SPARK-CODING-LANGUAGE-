$import "graphics"

fn wheel(x,y) -> void
    color 12,10,29
    draw circle x,y,9
    color 184,179,222
    draw ring x,y,6
    draw circle x,y,3

fn coupe(x,y) -> void
    color 32,15,48
    draw rect x-57,y+2,114,5
    color 249,70,65
    draw rect x-50,y-14,100,13
    draw rect x-46,y-17,78,4
    for j in 0..13
        draw line x-32+j,y-17-j,x+24-j,y-17-j
    color 39,31,76
    for j in 0..10
        draw line x-27+j,y-18-j,x+20-j,y-18-j
    color 255,171,85
    draw rect x-8,y-29,3,13
    draw line x-49,y-14,x+48,y-14
    draw rect x-19,y-30,31,2
    color 145,24,61
    draw rect x-50,y-6,100,6
    color 255,243,173
    draw rect x+42,y-13,8,4
    color 255,32,101
    draw rect x-50,y-13,5,5
    wheel(x-31,y)
    wheel(x+31,y)

fn main()
    pixel_bits 32
    pixel_size 3,3
    window 320,180,"Sparks / Night Drive"
    mut x = 155
    mut frame = 0
    loop is_open()
        if key_down("esc")
            break
        if key_down("left") and x > 56
            x -= 2
        if key_down("right") and x < 263
            x += 2
        for y in 0..116
            color 32+y*2,19+y/2,80+y/2
            draw line 0,y,319,y
        color 255,196,101
        draw circle 227,77,33
        for i in 0..6
            color 205,77,129
            draw rect 192,77+i*5,70,1+i/3
        for i in 0..24
            let h = 12+(i*73)%35
            color 52,31,84
            draw rect i*14,119-h,14,h
            color 244,121,128
            for k in 0..h/6
                draw rect i*14+4,122-h+k*6,3,2
        color 23,19,48
        draw rect 0,115,320,65
        color 106,65,127
        draw line 0,120,319,120
        draw line 0,122,319,122
        color 254,177,105
        for i in 0..8
            draw rect i*44-frame%44,158,26,2
        coupe(x,141)
        color "white"
        draw text 12,12,"NIGHT DRIVE" {font "builtin", size 16}
        color 255,187,167
        draw text 12,33,"SPARKS / SGCC 0.8",1
        draw text 12,168,"LEFT / RIGHT   MOVE",1
        draw text 260,168,"ESC  EXIT",1
        show
        frame = (frame+3)%1320
