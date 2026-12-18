// This intentionally triggers a checked bounds error. No invalid write.
fn main()
    let a = alloc(4)
    print a[99]
