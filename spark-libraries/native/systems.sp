fn main()
    mut a = alloc(2)
    a[0] = 42
    a[1] = 7
    let saved = clone(a)
    resize(a, 6)
    a[0] = 99
    print "grown", len(a), a[1], a[5]
    print "copy", saved[0], a[0]
    let small = resized(a, 1)
    print "shrink", len(small), small[0]
    resize(a, 0)
    print "empty", len(a)
    spasm
        clobber "eax"
        asm "xorl %eax, %eax"
        hex "90 90"
    let answer = asm_i32("roll $1, %0", saved[0])
    print "rotate", answer
