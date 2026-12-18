fn early(n)
    let a = [n, n+1]
    if n > 0
        let b = [a[1]]
        return b[0]
    return a[0]

fn main()
    mut total = 0
    for i in 0..10000
        mut scratch = alloc(16384)
        scratch[16383] = early(i)
        if i%2 == 0
            continue
        loop
            let inner = [2, 4]
            total += inner[0]
            break
        if i%3 == 0
            rs!(scratch)
    print total
