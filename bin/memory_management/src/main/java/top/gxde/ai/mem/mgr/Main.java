package top.gxde.ai.mem.mgr;

/** Entry point with a small smoke-test loop. */
public class Main {
  /** Prints a greeting and a short counting loop. */
  public static void main(String[] args) {
    System.out.println("Hello and welcome!");

    for (int i = 1; i <= 5; i++) {
      System.out.println("i = " + i);
    }
  }
}
