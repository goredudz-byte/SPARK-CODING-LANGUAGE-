fn fib(n: int) -> int
    if n < 2
        return n
    return fib(n-1) + fib(n-2)

fn square(n) => n*n

fn main()
    print "Sparks native"
    mut sum = 0
    for i in 0..10
        if i == 3
            continue
        sum += square(i)
    print "sum", sum
    print "fib", fib(10)
    print "logic", true or (1/0 == 0)
    print "math", -17/5, -17%5, 0
