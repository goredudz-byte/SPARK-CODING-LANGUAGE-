struct Beam
    stress: u16
    id: u8
    force: i64

fn load(p: ptr_Beam, amount: u16) -> void
    p.stress += amount
    p.force += i64(amount)

fn bump(p: ptr_i32) -> void
    p[0] += 1

fn main()
    mut beam = Beam {id: u8(3), stress: u16(55), force: 5000000000}
    let saved = beam
    load(addr(beam), u16(15))
    print "beam", beam.id, beam.stress, beam.force
    print "copy", saved.stress
    mut n = 41
    bump(addr(n))
    print "pointer", n
    print "wrap", u8(255)+u8(1), i8(255), u64(-1)
