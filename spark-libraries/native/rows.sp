$import "graphics"
fn stripe(data: raw,row) -> void
    data[row] = row+1
    color row,110,240
    draw pixel 0,row
fn main()
    window 1,128,"Row test"
    let data = raw_alloc(128)
    parallel_rows(stripe,data,128)
    mut sum = 0
    for k in 0..128
        sum += data[k]
    print sum
    rs!(data)
    show
