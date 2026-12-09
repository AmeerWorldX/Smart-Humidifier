// Change each card's color while the mouse is over it
document.addEventListener("DOMContentLoaded", () => {
  console.log("script.js loaded"); // you can delete this line once hover works

  const hoverColors = [
    "#d6e4ff", // blue
    "#cdf3ea", // teal
    "#ffe9b0", // amber
    "#ffd9d6", // coral
    "#e3dcff", // lavender
    "#d8f5c9"  // green
  ];

  document.querySelectorAll(".card").forEach((card, i) => {
    const color = hoverColors[i % hoverColors.length];
    card.style.transition = "background-color 0.2s ease";

    card.addEventListener("mouseenter", () => {
      card.style.backgroundColor = color;
    });

    card.addEventListener("mouseleave", () => {
      card.style.backgroundColor = ""; // back to the CSS color
    });
  });
});