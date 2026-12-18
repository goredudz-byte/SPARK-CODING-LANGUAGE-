fn select_text(ready: bool, s: str) -> str
    if ready
        return s
    else
        return "bad"

fn main()
    mut n = 0
    loop n < 10
        n += 1
        if n == 4
            break
    mut pairs = 0
    for a in 0..n
        for b in 0..a
            pairs += 1
    print select_text(not false and pairs == 6, "ok"), pairs
    print -100, 7%3, -2*3, 1 <= 1, 9 != 9
