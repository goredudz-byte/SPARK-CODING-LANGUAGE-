// One deliberately outstanding mapping. The OS reclaims it at process exit.
fn main()
    let experiment = raw_alloc(8)
    experiment[0] = 17
    print "No automatic release", experiment[0]
