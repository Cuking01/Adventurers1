int main() {
    int result = 3;
    goto fill;
    int matrix[2][2];
fill:
    matrix[1][0] = result + 4;
    return matrix[1][0];
}
