// Arrays belong to their declaring block. Parameters borrow them.
fn sum(a: array) -> int
    mut total = 0
    for i in 0..len(a)
        total += a[i]
    return total

fn score(n)
    mut data = alloc(n)
    for i in 0..n
        data[i] = i*i
    if n > 3
        let bonus = [2, 3]
        return sum(data) + sum(bonus)
    return sum(data)

fn main()
    mut values = [10, 20, 30]
    values[1] += 5
    print "sum", sum(values)
    values = [values[0], score(5)]
    print "replaced", sum(values)
    rs!(values)
    print "after release", len(values)
    let manual = raw_alloc(2)
    manual[0] = 42
    print "manual", manual[0]
    rs!(manual)
